#![cfg_attr(not(test), no_std)]
// Rust-модуль работает без ОС, аллокатора, зависимостей и стандартной библиотеки.
use core::{slice, str};

#[repr(C)]
pub struct Command {
    pub argc: u32,
    pub offsets: [u16; 12],
}

// Возвращаем коды ошибок через C ABI: 1 — кавычки, 2 — аргументы, 3 — ввод.
fn parse(line: &mut [u8], len: usize) -> Result<Command, i32> {
    if len >= line.len() || len > 255 { return Err(3); }
    let mut result = Command { argc: 0, offsets: [0; 12] };
    let (mut read, mut write) = (0, 0);
    while read < len {
        while read < len && (line[read] == b' ' || line[read] == b'\t') { read += 1; }
        if read == len { break; }
        if result.argc == 12 { return Err(2); }
        result.offsets[result.argc as usize] = write as u16;
        result.argc += 1;
        let mut quote = 0;
        while read < len {
            let c = line[read];
            if quote == 0 && (c == b' ' || c == b'\t') { read += 1; break; }
            read += 1;
            if (c == b'\'' || c == b'"') && (quote == 0 || quote == c) {
                quote = if quote == 0 { c } else { 0 };
            } else if c == b'\\' && quote != b'\'' {
                if read == len { return Err(3); }
                line[write] = line[read]; write += 1; read += 1;
            } else {
                line[write] = c; write += 1;
            }
        }
        if quote != 0 { return Err(1); }
        line[write] = 0;
        write += 1;
    }
    Ok(result)
}

/// Контракт FFI: line содержит len+1 доступных для записи байтов, out корректен.
#[no_mangle]
pub unsafe extern "C" fn magnus_parse(line: *mut u8, len: usize, out: *mut Command) -> i32 {
    if line.is_null() || out.is_null() || len > 255 { return 3; }
    match parse(slice::from_raw_parts_mut(line, len + 1), len) {
        Ok(command) => { out.write(command); 0 }
        Err(code) => code,
    }
}

// C-строки ограничены размером строки оболочки; бесконечное чтение исключено.
unsafe fn text<'a>(ptr: *const u8) -> Result<&'a str, i32> {
    if ptr.is_null() { return Err(3); }
    for n in 0..256 {
        if *ptr.add(n) == 0 {
            return str::from_utf8(slice::from_raw_parts(ptr, n)).map_err(|_| 3);
        }
    }
    Err(3)
}

fn calculate(a: &str, op: &str, b: &str) -> Result<i64, i32> {
    let a = a.parse::<i64>().map_err(|_| 1)?;
    let b = b.parse::<i64>().map_err(|_| 1)?;
    match op {
        "+" => a.checked_add(b),
        "-" => a.checked_sub(b),
        "*" => a.checked_mul(b),
        "/" if b == 0 => return Err(2),
        "/" => a.checked_div(b),
        "%" if b == 0 => return Err(2),
        "%" => a.checked_rem(b),
        _ => return Err(3),
    }.ok_or(4)
}

/// Выходной указатель должен указывать на доступный i64; аргументы — C-строки.
#[no_mangle]
pub unsafe extern "C" fn magnus_calculate(a: *const u8, op: *const u8, b: *const u8, out: *mut i64) -> i32 {
    if out.is_null() { return 3; }
    let result = (|| calculate(text(a)?, text(op)?, text(b)?))();
    match result { Ok(value) => { out.write(value); 0 }, Err(code) => code }
}

/// FNV-1a: контрольная сумма, не криптографическая хеш-функция.
#[no_mangle]
pub unsafe extern "C" fn magnus_checksum(data: *const u8, len: usize) -> u64 {
    if data.is_null() { return 0; }
    let mut hash = 0xcbf29ce484222325_u64;
    for &byte in slice::from_raw_parts(data, len) {
        hash ^= u64::from(byte);
        hash = hash.wrapping_mul(0x100000001b3);
    }
    hash
}

#[cfg(not(test))]
extern "C" { fn panic(message: *const u8); }
#[cfg(not(test))]
#[panic_handler]
fn panic_handler(_: &core::panic::PanicInfo) -> ! {
    unsafe { panic(b"Rust panic\0".as_ptr()); }
    loop { core::hint::spin_loop(); }
}

#[cfg(test)]
mod tests {
    use super::*;
    fn tokens(input: &str) -> Result<Vec<String>, i32> {
        let mut data = input.as_bytes().to_vec(); data.push(0);
        let command = parse(&mut data, input.len())?;
        Ok(command.offsets[..command.argc as usize].iter().map(|&offset| {
            let bytes = &data[offset as usize..];
            String::from_utf8(bytes[..bytes.iter().position(|&b| b == 0).unwrap()].to_vec()).unwrap()
        }).collect())
    }
    #[test] fn quotes_and_escapes() {
        assert_eq!(tokens("  write note \"hello world\" ").unwrap(), ["write", "note", "hello world"]);
        assert_eq!(tokens("echo '' a\\ b 'x\\y'").unwrap(), ["echo", "", "a b", "x\\y"]);
        assert_eq!(tokens("echo a\" b\"c").unwrap(), ["echo", "a bc"]);
    }
    #[test] fn malformed_input() {
        assert_eq!(tokens("echo 'oops").err(), Some(1));
        assert_eq!(tokens("a b c d e f g h i j k l m").err(), Some(2));
        assert_eq!(tokens("echo \u{005c}").err(), Some(3));
        assert!(tokens("").unwrap().is_empty());
        assert!(tokens(&"a".repeat(255)).is_ok());
        assert_eq!(tokens(&"a".repeat(256)).err(), Some(3));
    }
    #[test] fn arithmetic_boundaries() {
        assert_eq!(calculate("-42", "*", "2"), Ok(-84));
        assert_eq!(calculate("1", "/", "0"), Err(2));
        assert_eq!(calculate("9223372036854775807", "+", "1"), Err(4));
        assert_eq!(calculate("-9223372036854775808", "/", "-1"), Err(4));
        assert_eq!(calculate("-9223372036854775808", "+", "0"), Ok(i64::MIN));
        assert_eq!(calculate("abc", "+", "2"), Err(1));
    }
}


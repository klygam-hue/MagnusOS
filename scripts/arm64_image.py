"""Validate the ARM64 Image and PIE ELF without running an emulator."""
from pathlib import Path
import struct

def validate_image(data):
    if len(data)<64 or data[56:60]!=b'ARM\x64':
        raise ValueError('Missing Linux ARM64 Image header')
    if struct.unpack_from('<I',data)[0]!=0x14000010:
        raise ValueError('The image must start with a branch to the entry point after the header')
    offset,size,flags=struct.unpack_from('<QQQ',data,8)
    if offset!=0x80000 or flags!=8 or size<len(data) or size>16*1024*1024 or size%16384:
        raise ValueError('Invalid ARM64 Image size, layout, or flags')
    if any(data[32:56]) or any(data[60:64]):
        raise ValueError('Reserved Image fields must be zero')
    return size

def validate_elf(path,image):
    d=Path(path).read_bytes()
    if d[:6]!=b'\x7fELF\x02\x01' or struct.unpack_from('<HH',d,16)!=(3,183):
        raise ValueError('Expected a little-endian AArch64 PIE ELF')
    size=validate_image(image)
    phoff=struct.unpack_from('<Q',d,32)[0]
    shoff=struct.unpack_from('<Q',d,40)[0]
    phsize,phnum,shsize,shnum=struct.unpack_from('<HHHH',d,54)
    symbols={}
    for i in range(phnum):
        p=phoff+i*phsize
        kind,flags=struct.unpack_from('<II',d,p)
        if kind==1 and flags&3==3: raise ValueError('The ELF contains a writable and executable segment')
    sections=[struct.unpack_from('<IIQQQQIIQQ',d,shoff+i*shsize) for i in range(shnum)]
    for s in sections:
        if s[1]!=2: continue
        names=sections[s[6]]; strings=d[names[4]:names[4]+names[5]]
        for p in range(s[4],s[4]+s[5],s[9]):
            name,_,_,_,value,_=struct.unpack_from('<IBBHQQ',d,p)
            symbols[strings[name:strings.find(b'\0',name)].decode()]=value
    if symbols.get('_start')!=0 or symbols.get('__image_end')!=size or symbols.get('stack_guard',1)%16384:
        raise ValueError('The ELF and Image layouts do not match')
    count=0
    for s in sections:
        if s[1]!=4: continue
        for p in range(s[4],s[4]+s[5],s[9]):
            target,kind,addend=struct.unpack_from('<QQq',d,p)
            slot=any(section[2]&3==3 and section[1]!=8 and section[3]<=target and target+8<=section[3]+section[5] for section in sections)
            if kind!=1027 or target%8 or not slot or not symbols['__ro_start']<=target<=symbols['__bss_start']-8 or not 0<=addend<=size:
                raise ValueError(f'Unsupported or unsafe PIE relocation: {kind} at {target:x}')
            count+=1
    return {'reserved_bytes':size,'relative_relocations':count,'writable_executable_segments':0}

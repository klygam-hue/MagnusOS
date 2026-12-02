"""Проверяет полноту каталога и генерирует статическую C-таблицу переводов."""
import ast
import json
from pathlib import Path
import re
ROOT=Path(__file__).resolve().parent.parent
STR=r'"(?:\\.|[^"\\])*"'
def literals(text):
    return [''.join(ast.literal_eval(s) for s in re.findall(STR,m.group()))
            for m in re.finditer(r'(?:'+STR+r'\s*)+',text)]
def messages():
    found=set()
    for path in sorted(list((ROOT/'src').rglob('*'))+list((ROOT/'arch').rglob('*'))):
        if path.suffix not in ('.c','.cpp'):continue
        text=path.read_text(encoding='utf-8')
        for match in re.finditer(r'\b(?:console_message|message|line|panic|expect)\s*\(',text):
            start=match.end();pos=start;depth=1
            while pos<len(text) and depth:
                if text[pos]=='"':
                    end=re.match(STR,text[pos:]);pos+=len(end.group());continue
                if text[pos]=='(':depth+=1
                elif text[pos]==')':depth-=1
                pos+=1
            found.update(literals(text[start:pos-1]))
        if path.name=='pci_inventory.c':
            found.update(literals(re.sub(r'(?m)^#.*$','',text)))
        if path.name=='interrupts.cpp':
            found.update(literals(text[text.index('exceptions[]'):text.index('};',text.index('exceptions[]'))]))
        if path.name=='mobile.cpp':found.update(('none','serial GNSS (untrusted)','manual test NMEA'))
    found.add('Rust panic')
    return {s for s in found if s and any(c.isalpha() for c in s)}
def generate(path):
    catalog=json.loads((ROOT/'locales/ru.json').read_text(encoding='utf-8'))
    missing=messages()-catalog.keys()
    if missing:raise RuntimeError('Нет русского перевода: '+repr(sorted(missing)))
    for key,value in catalog.items():
        if not isinstance(value,str) or not value or any(ord(c)<32 and c not in '\n\r\t' for c in value):
            raise RuntimeError('Некорректный перевод: '+repr(key))
    lines=['/* Сгенерировано из locales/ru.json. Не редактировать вручную. */','#include "i18n.h"','const I18nEntry i18n_catalog[] = {']
    lines += ['    {'+json.dumps(key,ensure_ascii=False)+', '+json.dumps(catalog[key],ensure_ascii=False)+'},' for key in sorted(catalog)]
    lines += ['};','const size_t i18n_catalog_count = sizeof(i18n_catalog)/sizeof(i18n_catalog[0]);','']
    Path(path).write_text('\n'.join(lines),encoding='utf-8')
    return len(catalog)
if __name__=='__main__':
    import sys
    if '--extract' in sys.argv:print(json.dumps(sorted(messages()),ensure_ascii=False,indent=2))
    else:print('Каталог: '+str(generate(ROOT/'build/i18n_catalog.c'))+' сообщений')

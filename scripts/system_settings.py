"""Shared theme catalog for host configuration and the freestanding kernel."""
import json
import re
from pathlib import Path
ROOT=Path(__file__).resolve().parent.parent
DEFAULT={'theme':'midnight','foreground':7,'background':0,'accent':10,'scale':0,'prompt':'magnus> ','language':'en','welcome':True}

def themes():
    catalog=json.loads((ROOT/'config/themes.json').read_text(encoding='utf-8'))
    if not isinstance(catalog,dict) or not 1<=len(catalog)<=16 or next(iter(catalog))!='midnight':
        raise ValueError('The catalog must start with midnight and contain 1 to 16 themes')
    for name,theme in catalog.items():
        if not re.fullmatch(r'[a-z][a-z0-9_-]{0,18}',name) or not isinstance(theme,dict):
            raise ValueError('Invalid theme name or definition')
        palette_colors(theme.get('palette'))
        for key in ('foreground','background','accent'):
            if type(theme.get(key)) is not int or not 0<=theme[key]<16:
                raise ValueError('Theme color indices must be between 0 and 15')
    return catalog


def palette_colors(palette):
    if not isinstance(palette,list) or len(palette)!=16 or any(
        not isinstance(c,str) or not re.fullmatch(r'[0-9a-fA-F]{6}',c) for c in palette):
        raise ValueError('The palette must contain 16 RRGGBB colors')
    return [int(c,16) for c in palette]

def profile(config):
    catalog=themes()
    if not isinstance(config,dict) or set(config)-set(DEFAULT)-{'palette'}: raise ValueError('Unknown system setting')
    result=DEFAULT.copy(); result.update(config)
    if not isinstance(result['theme'],str) or result['theme'] not in catalog: raise ValueError('Unknown theme')
    for key in ('foreground','background','accent'):
        if key not in config: result[key]=catalog[result['theme']][key]
        if type(result[key]) is not int or not 0<=result[key]<16: raise ValueError('The color index must be between 0 and 15')
    if type(result['scale']) is not int or not 0<=result['scale']<=3: raise ValueError('Scale must be between 0 and 3. Use 0 for automatic scaling')
    if result['language'] != 'en' or type(result['welcome']) is not bool: raise ValueError('Expected language en and a boolean welcome setting')
    prompt=result['prompt']
    if not isinstance(prompt,str) or not 1<=len(prompt.encode('utf-8'))<48 or any(ord(c)<32 or 127<=ord(c)<160 or ord(c)==0xfffd for c in prompt): raise ValueError('The prompt must contain 1 to 47 UTF-8 bytes and no control characters')
    palette=result.get('palette',catalog[result['theme']]['palette'])
    colors=palette_colors(palette)
    lines=['version=1','theme='+result['theme']]
    lines += [key+'='+str(result[key]) for key in ('foreground','background','accent','scale')]
    lines += ['welcome='+('on' if result['welcome'] else 'off'),'language='+result['language'],'prompt='+prompt]
    lines += [f'palette{i}={color:06X}' for i,color in enumerate(colors)]
    return '\n'.join(lines)+'\n'

def generate(destination,source=None):
    catalog=themes()
    config=json.loads(Path(source).read_text(encoding='utf-8')) if source and Path(source).is_file() else {}
    text=profile(config)
    lines=['#include "settings.h"','const SystemTheme system_themes[] = {']
    for name,theme in catalog.items():
        values=','.join('0x'+color for color in theme['palette'])
        lines.append('{'+json.dumps(name)+',{'+values+'},'+','.join(str(theme[key]) for key in ('foreground','background','accent'))+'},')
    lines += ['};',f'const size_t system_theme_count={len(catalog)};',
              'const char boot_settings_profile[]='+json.dumps(text,ensure_ascii=False)+';','']
    Path(destination).write_text('\n'.join(lines),encoding='utf-8')

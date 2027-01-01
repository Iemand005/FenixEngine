import re

path = 'WebXR.js'
with open(path, 'r', encoding='utf-8') as f:
    lines = f.readlines()

type_map = {
    'module': 'Module',
    'url': 'string',
    'stamp': 'string',
    'exportName': 'string | null',
    'script': 'HTMLScriptElement | null',
    'name': 'string',
    'text': 'string',
    'path': 'string',
    'detail': 'any',
    'width': 'number',
    'height': 'number',
    'amplitude': 'number',
    'durationMs': 'number',
    'hand': 'number',
    'index': 'number',
    'base': 'number',
    'time': 'number',
    'needed': 'number',
    'legacy': 'boolean',
    'supported': 'boolean | number',
    'value': 'any',
    'args': 'any[]',
    'source': 'any',
    'state': 'any',
    'session': 'any',
    'left': 'any',
    'right': 'any',
    'view': 'any',
    'xrPose': 'any',
    'scriptUrlOrConfig': 'any',
    'scriptUrl': 'any',
    'config': 'any',
    'canvas': 'HTMLCanvasElement | null',
    'gl': 'any',
    'err': 'any',
    'e': 'any',
    'frame': 'any',
    'prop': 'string',
    'code': 'number',
    'size': 'number',
    'ptr': 'number',
    'count': 'number',
    'args': 'any[]',
}

def type_for(param):
    param = param.strip()
    if not param:
        return None
    # remove default assignment
    if '=' in param:
        param = param.split('=')[0].strip()
    # rest param
    if param.startswith('...'):
        return 'any[]'
    # destructuring or complex
    if not re.match(r'^[A-Za-z_$][\w$]*$', param):
        return 'any'
    return type_map.get(param, 'any')

patterns = [
    re.compile(r'^(\s*)function\s+[A-Za-z_$][\w$]*\s*\(([^)]*)\)\s*\{'),
    re.compile(r'^(\s*)[A-Za-z_$][\w$]*(?:\.[A-Za-z_$][\w$]*)*\s*=\s*function\s*\(([^)]*)\)\s*\{'),
    re.compile(r'^(\s*)[A-Za-z_$][\w$]*\s*:\s*function\s*\(([^)]*)\)\s*\{'),
]

out = []
i = 0
n = len(lines)
while i < n:
    line = lines[i]
    matched = None
    for pat in patterns:
        m = pat.match(line)
        if m:
            matched = m
            break
    if matched:
        indent = matched.group(1)
        params_str = matched.group(2)
        # check if previous non-empty line is end of jsdoc
        prev_idx = len(out) - 1
        while prev_idx >= 0 and out[prev_idx].strip() == '':
            prev_idx -= 1
        skip = False
        if prev_idx >= 0 and '*/' in out[prev_idx]:
            skip = True
        if not skip:
            params = [p.strip() for p in params_str.split(',') if p.strip() != '']
            # filter empty
            params = [p for p in params if p]
            if params:
                types = [(p, type_for(p)) for p in params]
                if len(types) == 1:
                    p, t = types[0]
                    out.append(f"{indent}/** @param {{{t}}} {p} */\n")
                else:
                    out.append(f"{indent}/**\n")
                    for p, t in types:
                        out.append(f"{indent} * @param {{{t}}} {p}\n")
                    out.append(f"{indent} */\n")
    out.append(line)
    i += 1

with open(path, 'w', encoding='utf-8') as f:
    f.writelines(out)
print("done")
PYEOF
python3 insert_jsdoc.py
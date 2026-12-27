"""Builds strips.cpp with the game's own Bolt look: python3 tools/spellfx/strips.py <the program's path>"""
import os, re, subprocess, sys, tempfile
H = os.path.dirname(os.path.abspath(__file__)); G = H + '/../../game'; SIM = G + '/Plugins/ColonySim/Source/ColonySim'
text = open(G + '/Source/Rim3DEditor/SpellFxShader.h').read()
code = '\n'.join(m.replace('\\"', '"') for m in re.findall(r'^\t"(.*)\\n"', text, re.M))
def pick(name):
    lines = code.split('\n'); i = next(k for k, l in enumerate(lines) if re.match(r'float[34]? %s\(' % name, l)); j = i
    while not lines[j].endswith('}') or (j == i and lines[j].count('{') != lines[j].count('}')) or (j > i and lines[j] != '}'): j += 1
    return '\n'.join(lines[i:j + 1])
with tempfile.TemporaryDirectory() as d:
    open(d + '/strips_look.inc', 'w').write('\n'.join(pick(n) for n in ('Hash1', 'Lump', 'Bolt')))
    subprocess.check_call(['g++', '-O3', '-march=native', '-ffast-math', '-fsingle-precision-constant', '-std=c++20', '-I' + d, '-I' + H, '-I' + SIM + '/Public', H + '/strips.cpp', SIM + '/Private/Lightning.cpp', '-o', sys.argv[1]])

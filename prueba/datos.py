import os, json, wave, struct, math
base = os.path.join(os.environ['USERPROFILE'], 'Music', 'prueba'); names = []
for folder, n in [('Baterias', 'Kick 01'), ('Baterias', 'Kick 02'), ('Voces', 'Coro'), ('Bajos', 'Bajo')]:
    d = os.path.join(base, folder); os.makedirs(d, exist_ok=True)
    with wave.open(os.path.join(d, n + '.wav'), 'wb') as w:
        w.setparams((1, 2, 22050, 0, 'NONE', 'NONE'))
        w.writeframes(b''.join(struct.pack('<h', int(9000 * math.sin(i / 9))) for i in range(9000)))
s = os.path.join(os.environ['APPDATA'], 'SampleManager'); os.makedirs(s, exist_ok=True)
json.dump({'folders': [base], 'files': [], 'edits': {}, 'settings': {'sizeFull': '1000,700'}}, open(os.path.join(s, 'library.json'), 'w'))

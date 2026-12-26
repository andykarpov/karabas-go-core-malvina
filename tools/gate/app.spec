# О60: the ready program: python -m PyInstaller --distpath dist --workpath build/pyi tools/gate/app.spec
# Windows, Linux: one file; macOS: an application without a picture in the Dock (it has no window)
import os
import sys

mac = sys.platform == 'darwin'
pic = os.path.join(SPECPATH, '..', '..', 'sdk', 'apps', 'burrow', 'icon.png')
a = Analysis([os.path.join(SPECPATH, 'app.py')], pathex=[SPECPATH], excludes=['tkinter', 'unittest', 'pydoc', 'numpy.f2py', 'PIL.ImageTk', 'PIL.ImageQt'])
z = PYZ(a.pure)
if mac:
    e = EXE(z, a.scripts, [], exclude_binaries=True, name='malvina-gate', console=False)
    BUNDLE(COLLECT(e, a.binaries, a.datas, name='malvina-gate'), name='Malvina Gate.app', icon=pic, bundle_identifier='uk.karabas.malvina-gate', version='1.0',
           info_plist={'LSUIElement': True, 'NSHighResolutionCapable': True})
else:
    EXE(z, a.scripts, a.binaries, a.datas, name='malvina-gate', console=not sys.platform == 'win32', icon=pic if sys.platform == 'win32' else None)

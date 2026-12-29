"""Python itself as a folder that needs no installing, laid out as python.org's "embeddable package" is: python.py <folder>. Run by the Python that is to go in.
python.exe is the Python Software Foundation's own and has their signature. PyInstaller's starter does the same work, but virus scanners often take programs with it for malware."""
import importlib.util, marshal, os, shutil, sys, zipfile
to, home = sys.argv[1], sys.base_prefix; name = "python%d%d" % sys.version_info[:2]
os.makedirs(to, exist_ok=True)
if not os.path.isdir(os.path.join(home, "DLLs")):   # it is such a folder already
    for f in os.listdir(home):
        if f.endswith((".exe", ".dll", ".pyd", ".zip", "._pth", ".txt")):
            shutil.copyfile(os.path.join(home, f), os.path.join(to, f))
    sys.exit(print("Python %s, laid out before" % sys.version.split()[0]))
for f in ["python.exe", name + ".dll", "vcruntime140.dll", "vcruntime140_1.dll"] + ["DLLs/" + f for f in ("_ctypes.pyd", "_queue.pyd", "_socket.pyd", "_uuid.pyd", "_wmi.pyd", "libffi-8.dll", "select.pyd", "unicodedata.pyd")]:
    shutil.copyfile(os.path.join(home, f), os.path.join(to, os.path.basename(f)))
shutil.copyfile(os.path.join(home, "LICENSE.txt"), os.path.join(to, "python-license.txt"))
# without what connects, encrypts, tests or draws: nothing here uses it
leave = {"__pycache__", "site-packages", "test", "tests", "idlelib", "tkinter", "turtledemo", "ensurepip", "lib2to3", "pydoc_data", "venv", "msilib", "sqlite3", "curses", "dbm", "unittest", "xmlrpc", "wsgiref", "asyncio", "multiprocessing", "distutils", "__phello__"}
lib = os.path.join(home, "Lib"); n = 0
with zipfile.ZipFile(os.path.join(to, name + ".zip"), "w", zipfile.ZIP_STORED) as z:   # stored: the whole app is packed later
    for d, dirs, files in os.walk(lib):
        dirs[:] = sorted(x for x in dirs if x not in leave)
        for f in sorted(files):
            if f.endswith(".py"):
                rel = os.path.relpath(os.path.join(d, f), lib).replace(os.sep, "/")
                with open(os.path.join(d, f), "rb") as s:
                    code = compile(s.read(), rel, "exec", dont_inherit=True, optimize=0)
                z.writestr(zipfile.ZipInfo(rel + "c"), importlib.util.MAGIC_NUMBER + b"\0" * 12 + marshal.dumps(code)); n += 1
with open(os.path.join(to, name + "._pth"), "w", encoding="utf-8", newline="\n") as f:   # only these are looked through, whatever Python the computer has besides
    f.write(name + ".zip\n.\n")
print("Python %s: %d modules" % (sys.version.split()[0], n))

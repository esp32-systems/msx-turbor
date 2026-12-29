# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      getroms.py
#       Purpose :   Finds the MSX's ROMs among your files, whatever they are called.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 getroms.py <directory or .zip> [...]
#
#       They can't be downloaded from anywhere that is known to be allowed to give them away, so this looks
#       through what you have, and in zip files, for the right ones, by their SHA-256. They are put in
#       build/roms/msx-turbor with their right names, where the PC's emulator looks as well as in /systems/roms/msx-turbor
#       on its storage. "control.py roms" sends them from there to the SD card. See documents/roms.md.
#
import hashlib,os,sys,zipfile

TARGET = os.path.join(os.path.dirname(os.path.abspath(__file__)),"../../build/roms/msx-turbor")
ROMS = {                                                                        # Bytes, and SHA-256
    "msx1.rom":(32768,"bbc474afbf3a0a9f8f3ed7ed59a86fa526c3a21487ffa211636c4082a9e61bd5"),
    "msx2.rom":(32768,"4bc4ae85ca5f28246cd3e7b7e017d298ddd375603657f84ef2c7954bc2d9b919"),
    "msx2sub.rom":(16384,"6c6f421a10c428d960b7ecc990f99af1c638147f747bddca7b0bf0e2ab738300"),
    "msx2disk.rom":(16384,"26cf5bbdde918cafb4605267dc415528424ed5b5dcd028076bf72157ed5c37cb"),
}

def Files(source):                                                              # (where, size, a function to read it) of each
    if os.path.isfile(source): paths = [source]
    else: paths = [os.path.join(base,name) for base,_,names in os.walk(source) for name in sorted(names)]
    for path in paths:
        if path.lower().endswith(".zip") and zipfile.is_zipfile(path):
            with zipfile.ZipFile(path) as z:
                for info in z.infolist(): yield path + " : " + info.filename,info.file_size,lambda: z.read(info)
        else: yield path,os.path.getsize(path),lambda: open(path,"rb").read()

def Main(sources):
    wanted = { (size,sha):name for name,(size,sha) in ROMS.items() }
    sizes = { size for size,_ in ROMS.values() }
    found = set()
    for source in sources:
        for where,size,read in Files(source):
            if size not in sizes: continue
            data = read()
            name = wanted.get((size,hashlib.sha256(data).hexdigest()))
            if name is None or name in found: continue
            os.makedirs(TARGET,exist_ok = True)
            with open(os.path.join(TARGET,name),"wb") as f: f.write(data)
            found.add(name);print("{0} : {1}".format(name,where))
    missing = [name for name in ROMS if name not in found]
    if missing: sys.exit("Not found : " + ", ".join(missing))
    print("{0} ROMs, in {1}".format(len(ROMS),os.path.normpath(TARGET)))

if __name__ == "__main__":
    if len(sys.argv) < 2: sys.exit("usage : getroms.py <directory or .zip> [...]")
    Main(sys.argv[1:])

#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      machine.py
#       Purpose :   What belongs to the MSX in control.py.
#       Date :      27th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       control.py is the same in every emulator. The settings, and what they do, are at its start.
#
# *******************************************************************************************
# *******************************************************************************************

from control import *

NAME = "the MSX"
GREETING = "MSXCONTROL"
ROMS = "msx-turbor"
HAS = "sound regs load type joy menu tape rewind"
FRAME_RATE = 60
PARTS = [("CPU","the Z80 or R800"),("Video","the picture, on this core"),("Others","the sound and tape")]
REGISTERS = ["AF","BC","DE","HL","IX","IY","SP","PC","AF'","BC'","DE'","HL'","I","R","IM","IFF"]
FLAGS = ("AF","SZ5H3PNC")
JOYSTICK = { "up":0x01,"down":0x02,"left":0x04,"right":0x08,"fire":0x10,"b":0x20 }
JOYSTICK_WORD = "JOY"
LOAD_AT = None
TYPING = None

ALIASES.update({ "in":"disk","diska":"disk a","diskb":"disk b","carta":"cart a","cartb":"cart b" }) # Old words for them

MACHINES = ["msx1","msx2","msx2+","turbor","turbor-z80"]                      # MACHINE's

DRIVES = { "a":"2","b":"3" }                                                    # As PUT and IN number them

def Inside(link,what):                                                          # What is in a place, "" nothing
    reply = link.Command("IN")
    return { int(place,16):Text(name) for place,name in (item.split(":") for item in reply.split(",") if item != "") }.get(int(what),"")

def InDrive(link,drive,name = None):
    if name is not None: link.Command("PUT",drive,*([] if TakenOut(name) else [ Name(name) ]),timeout = 60)
    return Inside(link,drive)

@Command("cart [a | b] [name | -]","what is in the two cartridge slots, or change it, and restart","media",(0,2))
def Cart(link,storage,words,args):
    if words and words[0].lower() not in ("a","b"): words = [ "a" ] + words
    for slot in [ words[0].lower() ] if words else "ab":
        ShowIn(slot,InDrive(link,"ab".index(slot),*words[1:]))

@Command("machine [msx1|msx2|msx2+|turbor|turbor-z80] [r800]","show the machine, or change it, and reset. A turbo R has both processors",words = (0,2))
def MachineCommand(link,storage,words,args):
    if words and words[0] not in MACHINES: raise ControlError("It can be " + " or ".join(MACHINES))
    arguments = [ MACHINES.index(words[0]),1 if words[1:] == ["r800"] else 0 ] if words else []
    model,r800 = link.Command("MACHINE",*arguments,timeout = 60).split()
    print("{0}, with the {1}".format(MACHINES[int(model,16)].upper(),"R800" if r800 == "1" else "Z80"))

@Command("reset [cold]","reset the MSX ; cold clears the memory",words = (0,1))
def ResetCommand(link,storage,words,args):
    link.Command("RESET",*(["1"] if words else []))

@Command("pages","the slot in each of the processor's pages","memory")
def PagesCommand(link,storage,words,args):
    for page,slot in enumerate(link.Command("PAGES").split()):
        print("{0:04X} : slot {1}-{2}".format(page * 0x4000,int(slot,16) >> 2,int(slot,16) & 3))

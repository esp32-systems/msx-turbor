# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      openmsx.tcl
#       Purpose :   Plays the V9958 tests (gentests.py) on openMSX's V9958, in a C-BIOS MSX2+,
#                   writing screenshots and dumps for compare.py.
#       Date :      9th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk)
#
# *******************************************************************************************
# *******************************************************************************************
#
#       openmsx -machine C-BIOS_MSX2+ -script openmsx.tcl, with VDPTEST_DIR (the tests) and
#       VDPTEST_OUT (where the results go) set. The Z80 is parked in a loop with interrupts
#       off, so only the test touches the VDP. Throttle must stay on : with it off openMSX
#       draws no frames, so the screenshots are blank.
#
set dir $::env(VDPTEST_DIR)
set out $::env(VDPTEST_OUT)
set f [open [file join $dir tests.txt] r]
set steps [split [string trim [read $f]] "\n"]
close $f
set pc 0
set polls 0

proc vw {p v} { debug write ioports [expr {0x98 + $p}] $v }
proc vreg {r v} { vw 1 $v; vw 1 [expr {0x80 | $r}] }
proc status {n} { debug read {VDP status regs} $n }

proc save {name data} {
    set f [open $name wb]
    puts -nonewline $f $data
    close $f
}

#
#       Z80 : $C000 DI ; $C001 JR $C001, where it waits. The VDP's command engine only catches up
#       when the CPU uses the VDP (debug reads don't), so the Z80 does what a program would :
#           $C010   reads S#0, S#5, S#1 (clearing their flags)
#           $C040   waits for CE = 0 (the command finished)
#           $C060   waits for TR (or CE = 0), then writes the byte at $C0F0 to R#44
#           $C0A0   reads S#2
#           $C0C0   reads S#0 until F (the end of a frame), then S#5 (clearing the collision)
#       each setting R#15 back to 0 and going back to $C001.
#
proc park {} {
    set code {0xF3 0x18 0xFE}
    set a 0xC000
    foreach b $code { debug write memory $a $b ; incr a }
    set code {0xDB 0x99  0x3E 0x05 0xD3 0x99 0x3E 0x8F 0xD3 0x99  0xDB 0x99
              0x3E 0x01 0xD3 0x99 0x3E 0x8F 0xD3 0x99  0xDB 0x99
              0xAF 0xD3 0x99 0x3E 0x8F 0xD3 0x99  0xC3 0x01 0xC0}
    set a 0xC010
    foreach b $code { debug write memory $a $b ; incr a }
    set r15is2 {0x3E 0x02 0xD3 0x99 0x3E 0x8F 0xD3 0x99}
    set r15is0 {0xAF 0xD3 0x99 0x3E 0x8F 0xD3 0x99}
    set back {0xC3 0x01 0xC0}
    set a 0xC040
    foreach b [concat $r15is2 {0xDB 0x99 0x1F 0x38 0xFB} $r15is0 $back] { debug write memory $a $b ; incr a }
    set a 0xC060
    foreach b [concat $r15is2 {0xDB 0x99 0x47 0xE6 0x01 0x28 0x05 0x78 0xE6 0x80 0x28 0xF4} $r15is0 \
                      {0x3A 0xF0 0xC0 0xD3 0x99 0x3E 0xAC 0xD3 0x99} $back] { debug write memory $a $b ; incr a }
    set a 0xC0A0
    foreach b [concat $r15is2 {0xDB 0x99} $r15is0 $back] { debug write memory $a $b ; incr a }
    set a 0xC0C0
    foreach b [concat {0xDB 0x99 0xDB 0x99 0xE6 0x80 0x28 0xFA} {0x3E 0x05 0xD3 0x99 0x3E 0x8F 0xD3 0x99 0xDB 0x99} \
                      $r15is0 $back] { debug write memory $a $b ; incr a }
    reg pc 0xC000
}

#
#       Run the Z80 from an address until it is back waiting at $C001 : true when it is.
#
set zstarted 0
proc z80 {address} {
    global zstarted polls
    if {!$zstarted} { set zstarted 1 ; set polls 0 ; reg pc $address ; return 0 }
    if {([reg pc] == 0xC001 || [reg pc] == 0xC002) || [incr polls] > 200000} { set zstarted 0 ; return 1 }
    return 0
}

proc reset {} {
    for {set r 0} {$r <= 46} {incr r} { if {$r != 15} { vreg $r 0 } }
    vreg 15 0
    vreg 8 0x08                                             ;# VR : 64K DRAMs (as the MSX2 BIOS sets it)
    vreg 16 0
    foreach b {0x00 0x00 0x00 0x00 0x11 0x06 0x33 0x07 0x17 0x01 0x27 0x03 0x51 0x01 0x27 0x06
               0x71 0x01 0x73 0x03 0x61 0x06 0x64 0x06 0x11 0x04 0x65 0x02 0x55 0x05 0x77 0x07} { vw 2 $b }
    debug write_block VRAM 0 [string repeat "\x00" 0x20000]
    reg pc 0xC010                                           ;# clear the status flags
}

proc run {} {
    global steps pc dir out polls
    while {$pc < [llength $steps]} {
        set s [lindex $steps $pc]
        incr pc
        set a [lindex $s 1]
        switch [lindex $s 0] {
            test    { puts stderr "[lindex $s 1]" }
            reset   { reset }
            p       {
                vw $a [lindex $s 2]
                if {$a == 0} { after time 0.00002 run ; return }    ;# VRAM writes need an access slot
            }
            fill    {
                set f [open [file join $dir [lindex $s 2]] rb]
                debug write_block VRAM $a [read $f]
                close $f
            }
            wait    { after time [expr {$a / 60.0}] run ; return }
            cmdwait {                                       ;# the Z80 waits for CE = 0
                if {![z80 0xC040]} { incr pc -1 ; after time 0.00005 run ; return }
            }
            tr      {                                       ;# the Z80 waits for TR, writes R#44
                if {!$::zstarted} { debug write memory 0xC0F0 $a }
                if {![z80 0xC060]} { incr pc -1 ; after time 0.00001 run ; return }
            }
            vsync   {                                       ;# the Z80 waits for the frame end
                if {![z80 0xC0C0]} { incr pc -1 ; after time 0.00005 run ; return }
            }
            sync    {                                       ;# the Z80 reads S#2
                if {![z80 0xC0A0]} { incr pc -1 ; after time 0.00001 run ; return }
            }
            shot    { screenshot -raw -doublesize [file join $out "$a.png"] }
            dump    {
                save [file join $out "$a.vram"] [debug read_block VRAM 0 0x20000]
                save [file join $out "$a.status"] [debug read_block {VDP status regs} 0 10]
                save [file join $out "$a.regs"] [debug read_block {VDP regs} 0 47]
                save [file join $out "$a.palette"] [debug read_block {VDP palette} 0 32]
            }
        }
    }
    exit
}

after time 6 { park ; run }

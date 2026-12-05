# Wonderland Pinball for the Tandy 1000 EX

The fast Windows 3.0 real-mode build from RAVEPIN.IMG, separate from
the native ELKS/Nano-X port on main. The Windows build ran fast on a
physical Tandy 1000 EX by the owner's report; no hardware timing was taken.

Play with A and L for the flippers, Space for the plunger, P to pause,
and S to toggle sound. The game uses the original Wonderland table and
eight-substep physics. Cached drawing and smaller repaints keep moving
parts from redrawing the whole table.

Build from this folder in DOS with Microsoft C 6, LINK4, and your own
Windows 3.0 DDK. BUILD.BAT expects the compiler in C:\BIN, headers in
C:\DDK\286\INC and C:\INCLUDE, and libraries in C:\LIB. It emits
PINBALL.EXE. Run that file in Windows File Manager.

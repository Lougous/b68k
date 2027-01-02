
a (partial) b68k simulator.

starts with memory content provided as argument, loaded at address 0, in the same way as would go while bootstrapping from serial port.

commands:

commands | description
--- | --- 
r | show registers values 
b address | add breakpoint at address (hexadecimal) 
i | list breakpoints 
d [n] | delete breakpoint(s) 
\<Return\> | go to next instruction
c | continue forever (until breakpoint) 
+n | continue for *n* intructions (or breakpoint) 
mX %reg [len] | display memory content at address in register *%res* (%a0, %d4, %sp...) for *len* bytes.<br>*X* is b, w, or l for displaying memory as bytes, words or long
mX address [len] | display memory content at hexadecimal address for *len* bytes.<br>*X* is b, w, or l for displaying memory as bytes, words or long
q | quit program

When running (*c* or *+* command), execution can be stopped by hitting CTRL-C.

general behavior/status:
 * the PMMU is not implemented
 * the MFP UART connected to standard output/input
 * the IO board UART connects to /tmp/ttyV1 (see UART_DEVICE define within io.c)
 * the IO board SPI allows use of files (or devices) for both SD card interfaces
 * the AV board is not implemented (except a few AVMGR to trick flex configuration)

The IO board UART can be connected to a rfsd server by using a pair of virtual serial devices

```
socat -d -d PTY,raw,echo=0,link=/tmp/ttyV0 PTY,raw,echo=0,link=/tmp/ttyV1
rfsd -s /tmp/ttyV0 [any drive path]
```

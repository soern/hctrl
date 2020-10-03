/*****************************************************************************
 workaround for doxygen (or my lack of understanding), just ignore 
*****************************************************************************/
 
/**
\mainpage

 \par ds18x20.h - ds18x20 library
 \par onewire.h - onewire library

 \author Falk Brunner

 \version 1.00
 
 \par License:
 	\subpage LICENSE "Beerware License"
 
 \par Files:
	\subpage ds18x20.h \n
	\subpage ds18x20.c \n
	\subpage onewire.h \n
	\subpage onewire.c \n

 \par Description:
Developed on AVR plattform, but can be used with any other \n
AVR-Studio 4.18, WinAVR20100110 (avr-gcc 4.3.3) \n\n
Atomic access and IO access must be adapted to other plattforms! \n
Onewire operation is interrupt proof. During one single bit transmission \n
and onewire reset, interrupts are disabled for 100us. Between single bits \n
interrupts are enabled to allow servicing of interrupts. \n
 
 \par Example:
	Arduino plattform example
 \include ./onewire_demo.ino
 \page LICENSE Beerware License
 \include ./beerware.txt
 \page ONEWIRE.H onewire.h
 \include ./onewire.h
 \page ONEWIRE.C onewire.c
 \include ./onewire.c
*/

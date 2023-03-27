#!/bin/bash

if [ $1 -eq 1 ] ; then
	onoff=1
else
	onoff=0
fi

i=0; while [ $i -lt 16 ] ; do ./homectrl -p /dev/ttyUSB1 -a 57 -r $i $onoff ; i=$(($i+1)) ; done

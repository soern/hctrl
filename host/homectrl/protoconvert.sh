#!/bin/bash
grep -Eo 'ha_(bl485|type)_[^ ]+' ../../common/protocol.h | sed -r 's/ha_(bl485|type)_([^ ]+)/if (strcasecmp (str, "\2"))\n\treturn \0;/'



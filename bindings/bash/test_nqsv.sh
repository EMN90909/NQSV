#!/usr/bin/env bash
set -euo pipefail
printf "id name score\n1 alice 95\n2 bob 88\n" | awk '{if(NR==1)c=NF; else if(NF!=c)exit 1} END{print "BASH_NQSV_OK"}'

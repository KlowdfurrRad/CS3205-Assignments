#!/bin/bash

while read -r line; do
	for i in {1..10}; do
		./traceroute_CS3205.sh "$line" >> trace1
		sleep 2
	done
done < "./URLS1"

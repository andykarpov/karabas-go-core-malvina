#!/bin/bash
# О64, by hand (docker, the network; not in make check): two real nodes of Meshtastic on this PC, the firmware for Linux with a simulated radio;
# they hear each other over the docker network. A: 127.0.0.1:4403 (for the emulator's --usb-net or, by bridge.py, the board), B: 127.0.0.1:4404
# (the other side: any client of Meshtastic). Not --sim: it leaves out the encryption of private messages, and the other node refuses them.
#   real.sh start | stop;   then once, with the program "meshtastic" (pip install meshtastic), for both ports:
#   meshtastic --host 127.0.0.1:4403 --set lora.region EU_868 --set network.enabled_protocols 1    (the node restarts)
#   meshtastic --host 127.0.0.1:4403 --set-owner Малина --set-owner-short MLVN                     (it tells the others who it is)
set -e
IMAGE=meshtastic/meshtasticd@sha256:23e92b1331a3a471eaef0c63cbca4365ca40b3111a9781cfdbe5a5114e5773d4   # :beta of 2026-12-27, 2.7.26
HERE=$(cd "$(dirname "$0")" && pwd)
case $1 in
start)
	docker network inspect mv-mesh > /dev/null 2>&1 || docker network create mv-mesh > /dev/null
	for n in "a 4403 AA0000000A01" "b 4404 BB0000000B02"; do
		set -- $n
		docker run -d --restart on-failure --name "mv-mesh-$1" --network mv-mesh -p "127.0.0.1:$2:4403" -v "$HERE/simnode.yaml:/tmp/node.yaml:ro" \
			"$IMAGE" sh -c "while :; do meshtasticd --config=/tmp/node.yaml --hwid=$3 --fsdir=/root/m; sleep 1; done" > /dev/null
	done;;
stop)
	docker rm -f mv-mesh-a mv-mesh-b > /dev/null
	docker network rm mv-mesh > /dev/null;;
*) echo "real.sh start | stop"; exit 2;;
esac

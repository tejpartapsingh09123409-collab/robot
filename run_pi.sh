#!/bin/bash

PI_IP="192.168.2.45"
PI_USER="root"

echo "Waiting for Raspberry Pi SSH server..."

while ! nc -z -w 2 "$PI_IP" 22 2>/dev/null; do
    echo "Pi SSH server not ready. Retrying..."
    sleep 2
done

echo "SSH server is ready."
echo "Connecting to Raspberry Pi..."

exec ssh -o BatchMode=no \
         -o StrictHostKeyChecking=ask \
         "$PI_USER@$PI_IP"
#!/bin/bash
export PIDROID_HOME="$(cd "$(dirname "$0")" && pwd)"
echo "Settings: $PIDROID_HOME/config   Logs: $PIDROID_HOME/logs"
exec "$PIDROID_HOME/build/pidroid" "$@"

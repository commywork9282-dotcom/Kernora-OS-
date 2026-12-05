if [ -n "$XDG_RUNTIME_DIR" ] && [ -d "$XDG_RUNTIME_DIR" ]; then
    (
        opened=$(busctl get-property org.freedesktop.login1 /org/freedesktop/login1/session/auto org.freedesktop.login1.Session Timestamp 2>/dev/null)
        opened=${opened#t }
        case "$opened" in
            ''|*[!0-9]*) opened=$(date +%s%6N) ;;
        esac
        printf '[Login]\nopened=%s\n' "$((opened / 1000))" > "$XDG_RUNTIME_DIR/kernora-login"
    ) 2>/dev/null
fi

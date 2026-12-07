"""
Daemon utilities for mdrop2 - fork, detach, and PID file management.
"""
import os
import sys
import signal
import atexit


def daemonize(pidfile: str = None, stdin: str = '/dev/null', stdout: str = '/dev/null', stderr: str = '/dev/null'):
    """
    Fork the current process into a daemon.
    
    Args:
        pidfile: Path to PID file (optional)
        stdin: Path to redirect stdin (default: /dev/null)
        stdout: Path to redirect stdout (default: /dev/null)
        stderr: Path to redirect stderr (default: /dev/null)
    """
    # First fork
    try:
        pid = os.fork()
        if pid > 0:
            # Parent process - exit
            sys.exit(0)
    except OSError as e:
        sys.stderr.write(f"Fork #1 failed: {e}\n")
        sys.exit(1)
    
    # Decouple from parent environment
    os.chdir("/")
    os.setsid()
    os.umask(0)
    
    # Second fork
    try:
        pid = os.fork()
        if pid > 0:
            # Parent process - exit
            sys.exit(0)
    except OSError as e:
        sys.stderr.write(f"Fork #2 failed: {e}\n")
        sys.exit(1)
    
    # Redirect standard file descriptors
    sys.stdout.flush()
    sys.stderr.flush()
    
    si = open(stdin, 'r')
    so = open(stdout, 'a+')
    se = open(stderr, 'a+')
    
    os.dup2(si.fileno(), sys.stdin.fileno())
    os.dup2(so.fileno(), sys.stdout.fileno())
    os.dup2(se.fileno(), sys.stderr.fileno())
    
    # Write PID file with proper permissions (644: rw-r--r--)
    if pidfile:
        atexit.register(delete_pidfile, pidfile)
        # Create PID file with mode 644 (readable by owner and group, writable only by owner)
        fd = os.open(pidfile, os.O_CREAT | os.O_WRONLY | os.O_TRUNC, 0o644)
        try:
            with os.fdopen(fd, 'w') as f:
                f.write(f"{os.getpid()}\n")
        except Exception:
            os.close(fd)
            raise


def delete_pidfile(pidfile: str):
    """Delete PID file"""
    try:
        if os.path.exists(pidfile):
            os.remove(pidfile)
    except Exception:
        pass


def read_pidfile(pidfile: str) -> int:
    """Read PID from PID file"""
    try:
        with open(pidfile, 'r') as f:
            return int(f.read().strip())
    except (IOError, ValueError):
        return None


def is_running(pidfile: str) -> bool:
    """Check if daemon is running by checking PID file and process"""
    pid = read_pidfile(pidfile)
    if pid is None:
        return False
    
    # Check if process exists
    try:
        os.kill(pid, 0)  # Signal 0 doesn't kill, just checks if process exists
        return True
    except OSError:
        # Process doesn't exist
        return False


def stop_daemon(pidfile: str, signal_type=signal.SIGTERM):
    """Stop daemon by sending signal to PID from PID file"""
    pid = read_pidfile(pidfile)
    if pid is None:
        return False
    
    try:
        os.kill(pid, signal_type)
        return True
    except OSError:
        return False


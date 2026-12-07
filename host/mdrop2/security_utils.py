"""
Security utilities for mdrop2 - privilege dropping, chroot, socket permissions.
"""
import os
import pwd
import grp
import random
import stat
import sys
import shutil
from typing import Optional, Tuple
try:
    import resource
    RESOURCE_AVAILABLE = True
except ImportError:
    RESOURCE_AVAILABLE = False


def get_uid_max() -> int:
    """Get UID_MAX from system"""
    try:
        # Try to read from /etc/login.defs
        with open('/etc/login.defs', 'r') as f:
            for line in f:
                if line.startswith('UID_MAX'):
                    parts = line.split()
                    if len(parts) >= 2:
                        return int(parts[1])
    except Exception:
        pass
    
    # Fallback to common default
    return 60000


def get_gid_max() -> int:
    """Get GID_MAX from system"""
    try:
        # Try to read from /etc/login.defs
        with open('/etc/login.defs', 'r') as f:
            for line in f:
                if line.startswith('GID_MAX'):
                    parts = line.split()
                    if len(parts) >= 2:
                        return int(parts[1])
    except Exception:
        pass
    
    # Fallback to common default
    return 60000


def get_fhem_uid_gid() -> Optional[Tuple[int, int]]:
    """Get UID and GID for fhem user"""
    try:
        fhem_pw = pwd.getpwnam('fhem')
        # Use the user's primary GID from passwd entry
        # This is more reliable than looking for a group named "fhem"
        return (fhem_pw.pw_uid, fhem_pw.pw_gid)
    except KeyError:
        return None


def generate_random_uid_gid() -> Tuple[int, int]:
    """Generate random UID and GID > 75% of max"""
    uid_max = get_uid_max()
    gid_max = get_gid_max()
    
    uid_min = int(uid_max * 0.75)
    gid_min = int(gid_max * 0.75)
    
    uid = random.randint(uid_min, uid_max)
    gid = random.randint(gid_min, gid_max)
    
    return (uid, gid)


def drop_privileges(uid: int, gid: int) -> bool:
    """Drop privileges to specified UID/GID"""
    try:
        # Set GID first (requires root)
        os.setgid(gid)
        # Then set UID
        os.setuid(uid)
        return True
    except PermissionError:
        return False
    except Exception:
        return False


def setup_chroot(chroot_path: str) -> bool:
    """Attempt to chroot to specified path, copying DNS files for name resolution"""
    try:
        # Copy DNS-related files into chroot before chrooting
        # This allows DNS resolution to work after chroot
        dns_files = [
            ('/etc/resolv.conf', '/etc/resolv.conf'),
            ('/etc/hosts', '/etc/hosts'),
            ('/etc/nsswitch.conf', '/etc/nsswitch.conf'),
        ]
        
        for src, dst in dns_files:
            try:
                # Create destination directory if needed
                dst_path = os.path.join(chroot_path, dst.lstrip('/'))
                dst_dir = os.path.dirname(dst_path)
                if not os.path.exists(dst_dir):
                    os.makedirs(dst_dir, mode=0o755, exist_ok=True)
                
                # Copy file if source exists
                if os.path.exists(src):
                    shutil.copy2(src, dst_path)
                    # Set reasonable permissions (readable by all)
                    os.chmod(dst_path, 0o644)
            except Exception as e:
                # If copying fails, continue - DNS might still work with system defaults
                # or we can proceed without DNS (user can use IP addresses)
                pass
        
        os.chroot(chroot_path)
        os.chdir('/')
        return True
    except PermissionError:
        return False
    except Exception:
        return False


def setup_socket_permissions(socket_path: str, uid: Optional[int] = None, gid: Optional[int] = None) -> bool:
    """Set ownership and permissions on socket file"""
    try:
        if uid is not None and gid is not None:
            os.chown(socket_path, uid, gid)
        
        # Remove permissions for others (owner and group only)
        current_mode = os.stat(socket_path).st_mode
        # Remove other permissions: rwx (7) -> 0
        new_mode = current_mode & ~stat.S_IRWXO
        os.chmod(socket_path, new_mode)
        return True
    except Exception:
        return False


def ensure_directory(path: str, mode: int = 0o755) -> bool:
    """Ensure directory exists, create if necessary"""
    try:
        if not os.path.exists(path):
            os.makedirs(path, mode=mode)
        elif not os.path.isdir(path):
            return False
        return True
    except Exception:
        return False


def set_resource_limits() -> bool:
    """Set resource limits to prevent resource exhaustion attacks"""
    if not RESOURCE_AVAILABLE:
        return False
    
    try:
        # Limit core dumps (prevent information leakage)
        resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
        
        # Limit number of open file descriptors (reasonable limit)
        # Default is usually 1024, set to 256 which should be plenty
        soft, hard = resource.getrlimit(resource.RLIMIT_NOFILE)
        new_soft = min(256, soft)
        resource.setrlimit(resource.RLIMIT_NOFILE, (new_soft, hard))
        
        # Limit number of processes (prevent fork bombs)
        soft, hard = resource.getrlimit(resource.RLIMIT_NPROC)
        new_soft = min(32, soft)  # Allow some processes but not unlimited
        resource.setrlimit(resource.RLIMIT_NPROC, (new_soft, hard))
        
        return True
    except Exception:
        return False


def sanitize_environment():
    """Clear environment variables but preserve minimal locale settings for Python encodings"""
    # Clear all environment variables for maximum security
    # mdrop2 uses absolute paths for all operations and doesn't need PATH
    # All serial port operations use pyserial directly, no external commands
    # However, Python's idna encoding (used by MQTT libraries) requires locale settings
    # Preserve minimal locale to avoid "unknown encoding: idna" errors
    
    # Save locale if it exists, otherwise use minimal safe default
    saved_locale = os.environ.get('LANG', 'C.UTF-8')
    saved_lc_all = os.environ.get('LC_ALL', None)
    
    # Clear all environment variables
    os.environ.clear()
    
    # Restore minimal locale settings (needed for Python encodings like idna)
    # Use saved locale or fallback to C.UTF-8 (minimal but functional locale)
    locale_to_use = saved_locale or 'C.UTF-8'
    os.environ['LANG'] = locale_to_use
    # Use LC_ALL if it was set, otherwise use same as LANG
    os.environ['LC_ALL'] = saved_lc_all if saved_lc_all else locale_to_use
    
    # Explicitly set locale using locale module to ensure codecs are registered
    # This must be done before chroot so locale files are accessible
    try:
        import locale
        # Set locale explicitly - this registers encodings including idna
        locale.setlocale(locale.LC_ALL, locale_to_use)
    except (locale.Error, ImportError):
        # If locale setting fails, try fallback locales
        for fallback in ['C.UTF-8', 'C', 'POSIX']:
            try:
                locale.setlocale(locale.LC_ALL, fallback)
                os.environ['LANG'] = fallback
                os.environ['LC_ALL'] = fallback
                break
            except locale.Error:
                continue
    
    # Try to register idna codec explicitly to ensure it's available
    try:
        import codecs
        # Try to get the idna codec - this will register it if not already registered
        codecs.lookup('idna')
    except (LookupError, ImportError):
        # If idna codec isn't available, we'll have to handle it in MQTT connection
        pass


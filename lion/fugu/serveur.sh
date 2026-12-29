#!/bin/bash
# serveur.sh DIRECTORY PACKAGES MESSAGE
#
# Make DIRECTORY/serveur, a small Linux tree with the SSH server of Debian and one
# account, "essai", which exists only there. PACKAGES is the directory where you
# extracted openssh-server and openssh-sftp-server with dpkg-deb -x. The password is
# new each time; MESSAGE gets it, with the fingerprint of the key of the server.
# With FTP=1, it has the FTP server vsftpd too, from the packages vsftpd and libwrap0,
# and sftp-filtre, without which Cyberduck cannot rename a file.
set -e
here=$(dirname "$(readlink -f "$0")")
s=$1/serveur x=$2; mkdir -p "$s"; cd "$s"
mkdir -p bin etc/ssh usr/sbin usr/lib/openssh lib64 lib/x86_64-linux-gnu dev proc run/sshd var/empty var/log home/essai/dossier
cp /bin/busybox bin/; cp "$x"/usr/sbin/sshd usr/sbin/; cp "$x"/usr/lib/openssh/{sftp-server,sshd-auth,sshd-session} usr/lib/openssh/
pam=
if [ -n "$FTP" ]; then
	mkdir -p var/run/vsftpd/empty lib/x86_64-linux-gnu/security etc/pam.d; cp "$x"/usr/sbin/vsftpd usr/sbin/
	cp /usr/sbin/unix_chkpwd usr/sbin/ # pam_unix.so runs it
	pam=$(echo /lib/x86_64-linux-gnu/security/pam_{unix,permit}.so); cp $pam lib/x86_64-linux-gnu/security/
	printf 'auth required pam_unix.so\naccount required pam_permit.so\nsession required pam_permit.so\n' > etc/pam.d/vsftpd
	cat > etc/vsftpd.conf <<'Z'
listen=YES
listen_address=127.0.0.1
background=NO
anonymous_enable=NO
local_enable=YES
write_enable=YES
local_umask=022
utf8_filesystem=YES
pam_service_name=vsftpd
secure_chroot_dir=/var/run/vsftpd/empty
seccomp_sandbox=NO
isolate=NO
isolate_network=NO
vsftpd_log_file=/var/log/vsftpd.log
xferlog_enable=YES
log_ftp_protocol=YES
Z
fi
for b in usr/sbin/* usr/lib/openssh/* $pam; do
	LD_LIBRARY_PATH=$x/usr/lib/x86_64-linux-gnu ldd $b | awk '$3 ~ /^\// {print $3} $1 ~ /^\/lib64/ {print $1}'
done | sort -u | while read -r l; do
	case $l in /lib64/*) cp -L "$l" lib64/;; *) cp -L "$l" lib/x86_64-linux-gnu/;; esac
done
ln -s /lib/x86_64-linux-gnu usr/lib/x86_64-linux-gnu; ln -s busybox bin/sh
m=$(head -c 400 /dev/urandom | tr -dc 'a-z' | tr -d 'loiq' | head -c 8)
printf 'root:x:0:0:root:/:/bin/false\nsshd:x:100:65534::/run/sshd:/bin/false\nessai:x:1000:1000:essai:/home/essai:/bin/sh\n' > etc/passwd
# vsftpd does not start a session without these two
[ -z "$FTP" ] || printf 'ftp:x:101:65534::/var/empty:/bin/false\nnobody:x:65534:65534::/:/bin/false\n' >> etc/passwd
printf 'root:x:0:\nnogroup:x:65534:\nessai:x:1000:\n' > etc/group
printf 'root:*:20000:0:99999:7:::\nessai:%s:20000:0:99999:7:::\n' "$(echo "$m" | openssl passwd -6 -stdin)" > etc/shadow; chmod 600 etc/shadow
printf 'passwd: files\ngroup: files\nshadow: files\n' > etc/nsswitch.conf; echo /bin/sh > etc/shells
for t in rsa ed25519; do ssh-keygen -q -t $t -N '' -f etc/ssh/ssh_host_${t}_key -C serveur.essai; done
# The ssh of Mac OS X 10.7 is OpenSSH 5.6: it needs algorithms that are off by default
cat > etc/ssh/sshd_config <<'Z'
ListenAddress 127.0.0.1
HostKey /etc/ssh/ssh_host_rsa_key
HostKey /etc/ssh/ssh_host_ed25519_key
KbdInteractiveAuthentication no
UsePAM no
PermitRootLogin no
AllowUsers essai
AllowTcpForwarding no
HostKeyAlgorithms +ssh-rsa
KexAlgorithms +diffie-hellman-group14-sha1,diffie-hellman-group-exchange-sha1
Ciphers +aes128-cbc,aes256-cbc
MACs +hmac-sha1
Subsystem sftp /usr/lib/openssh/sftp-server
LogLevel VERBOSE
Z
if [ -n "$FTP" ]; then
	gcc -O2 -static -o usr/lib/openssh/sftp-filtre "$here/sftp-filtre.c"
	sed -i 's|^Subsystem sftp |&/usr/lib/openssh/sftp-filtre |' etc/ssh/sshd_config
fi
cat > start <<'Z'
#!/bin/busybox sh
# /init runs it in a chroot, with /dev and /proc
b=/bin/busybox; $b chown -R 1000:1000 /home/essai; $b chown 0:0 /home
[ -f /etc/vsftpd.conf ] && /usr/sbin/vsftpd /etc/vsftpd.conf &
exec /usr/sbin/sshd -D -E /var/log/sshd
Z
chmod 755 start
printf 'Bonjour depuis le serveur.\nL’été à Orléans : 25 €.\n' > home/essai/bonjour.txt
head -c 3000000 /dev/urandom > home/essai/gros-fichier.bin; echo 'Un fichier dans un dossier.' > home/essai/dossier/dedans.txt
( umask 077; cat > "$3" <<Z

  Compte d'essai, créé pour cette machine virtuelle seulement :
    serveur       serveur.essai
    utilisateur   essai
    mot de passe  $m
  Empreinte de la clé du serveur, à comparer avec celle que le programme affiche :
    $(ssh-keygen -lf etc/ssh/ssh_host_rsa_key.pub -E md5 | sed 's/.*MD5:\([0-9a-f:]*\).*/\1/')

Z
)

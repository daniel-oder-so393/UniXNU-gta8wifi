//! x200: one debug command for this port.
//!
//! It calls op10tool (akshaynexus/iOSPlus10, MIT) and oneios-tool
//! (akshaynexus/OneiOS, MIT) and passes every extra argument on.  Nothing here
//! flashes or writes to the tablet's partitions.

use std::net::UdpSocket;
use std::process::{exit, Command};

const USAGE: &str = "x200 <command> [args]

  boot-log [--uefi]    --uefi: the last UEFI boot from ramoops over adb (Android
                       side, usually needs root)
                       else: op10tool bootlog (kernel with the bootlog patch)
  panic <LOG>...       oneios-tool sym kernel: name the frames of a panic
  log --follow         print the kernel console from UDP 5140 (USB Ethernet)
  ctl <command>        op10tool ctl: ping, reboot, recovery, panic, ...
  phone <args>         oneios-tool phone (over adb)

Install the wrapped tools (macOS or Linux only; on Windows use WSL):
  cargo install --locked --git https://github.com/akshaynexus/iOSPlus10 op10tool
  cargo install --locked --git https://github.com/akshaynexus/OneiOS oneios-tool";

// The files pstore and Samsung's kernel may keep the previous boot's console in.
const LAST_BOOT: &str = "for f in /sys/fs/pstore/console-ramoops-0 /sys/fs/pstore/console-ramoops \
/sys/fs/pstore/dmesg-ramoops-0 /proc/last_kmsg; do \
if [ -r $f ]; then echo \"== $f\"; cat $f; ok=1; fi; done; [ -n \"$ok\" ]";

/// pstore is root-only on Android; fall back to the plain shell without su.
fn as_root(script: &str) -> String {
    format!("if su -c id >/dev/null 2>&1; then su -c '{script}'; else {script}; fi")
}

/// The wrapped command line, or None when it is not a plain pass-through.
fn plan(args: &[String]) -> Option<(&'static str, Vec<String>)> {
    let rest = args.get(1..).unwrap_or(&[]);
    let with = |head: &[&str]| head.iter().map(|s| s.to_string()).chain(rest.iter().cloned()).collect();
    Some(match args.first()?.as_str() {
        "boot-log" if rest == ["--uefi"] => ("adb", vec!["shell".into(), as_root(LAST_BOOT)]),
        "boot-log" => ("op10tool", with(&["bootlog"])),
        "panic" if !rest.is_empty() => ("oneios-tool", with(&["sym", "kernel"])),
        "ctl" => ("op10tool", with(&["ctl"])),
        "phone" => ("oneios-tool", with(&["phone"])),
        _ => return None,
    })
}

fn follow() -> std::io::Result<()> {
    let socket = UdpSocket::bind("0.0.0.0:5140")?;
    eprintln!("listening on UDP 5140, Ctrl-C to stop");
    let mut buf = [0u8; 65535];
    loop {
        let (len, _) = socket.recv_from(&mut buf)?;
        println!("{}", String::from_utf8_lossy(&buf[..len]).trim_end());
    }
}

fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    if args == ["log", "--follow"] {
        if let Err(error) = follow() {
            eprintln!("x200: UDP 5140: {error}");
            exit(1);
        }
        return;
    }
    let Some((tool, argv)) = plan(&args) else {
        eprintln!("{USAGE}");
        exit(2);
    };
    match Command::new(tool).args(argv).status() {
        Ok(status) => exit(status.code().unwrap_or(1)),
        Err(error) => {
            eprintln!("x200: cannot run {tool}: {error}\n\n{USAGE}");
            exit(127);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::plan;

    fn run(line: &str) -> Option<(&'static str, String)> {
        let args: Vec<String> = line.split_whitespace().map(String::from).collect();
        plan(&args).map(|(tool, argv)| (tool, argv.join(" ")))
    }

    #[test]
    fn wraps_the_right_tool() {
        assert_eq!(run("boot-log 2 --out x"), Some(("op10tool", "bootlog 2 --out x".into())));
        assert_eq!(run("panic a.log"), Some(("oneios-tool", "sym kernel a.log".into())));
        assert_eq!(run("ctl ping"), Some(("op10tool", "ctl ping".into())));
        assert_eq!(run("phone log --follow"), Some(("oneios-tool", "phone log --follow".into())));
        assert_eq!(run("boot-log --uefi").unwrap().0, "adb");
        assert_eq!(run("panic"), None);
        assert_eq!(run("flash"), None);
        assert_eq!(run(""), None);
    }
}

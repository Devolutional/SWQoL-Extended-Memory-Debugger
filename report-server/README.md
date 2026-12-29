# Bug report server

Saves what people send with **Report a bug** in the Live Editor: their message, their Steam ID and, if they leave it ticked, the latest crash dump. Nothing else about the sender is saved.

The official one runs at `http://51.81.86.64:8787`. This is all of its program.

## Set it up (Debian or Ubuntu)

Copy the setup script to the server, from this folder on your PC:

```
scp setup_bug_reports.sh you@51.81.86.64:
```

Then on the server:

```
bash setup_bug_reports.sh
```

Run it as your normal user. It asks for sudo by itself, and the server runs as you, but can never use sudo.

It holds a copy of `bug_report_server.py`, so it is the only file you need. It installs it as a service that starts with the server, opens port 8787 in ufw or firewalld if one of them is on, and checks that it answers. Running it again updates the server and keeps the reports. If your hoster has a firewall of its own, open TCP port 8787 there too.

To try it without installing anything: `python3 bug_report_server.py`

Last, open `http://51.81.86.64:8787` in a browser at home. The same answer there means that reports get through.

## The address in the editor

It is `REPORT_SERVER` in `src/version.h`, built into the program. If the server moves, change it there and in the README, and publish a new version. For your own PC alone, a file `report_server.txt` with another address next to `SWQoL + Memory Live Editor.exe` is enough.

## Read the reports

Every report has a folder of its own in `bug-reports` in your home folder on the server, named after the time it arrived (UTC) and the Steam ID it came from:

```
2026-12-29_17-38-05_76561190000000000/message.txt
2026-12-29_17-38-05_76561190000000000/crash.dmp
```

`crash.dmp` is there if one came with it, and its file date is when the crash happened. WinDbg and Visual Studio open it.

```
ls ~/bug-reports
tail -n +1 ~/bug-reports/*/message.txt
```

All reports of one person: `ls -d ~/bug-reports/*_76561190000000000*`. The name ends with `unknown` if the editor found no Steam ID. The ID is what the editor says, so somebody who builds their own program could send another one.

To copy them to your PC: `scp -r you@51.81.86.64:bug-reports .`

## Good to know

* It takes at most 30 reports a minute, 20 MB for each dump and 2 GB in all. The numbers are at the top of the script.
* `http` sends reports unencrypted. With a domain and a certificate, start it with `--cert` and `--key` and use an `https` address.
* Behind nginx, Apache or Caddy, those keep their own logs with addresses in them. Switch the log off for this site.

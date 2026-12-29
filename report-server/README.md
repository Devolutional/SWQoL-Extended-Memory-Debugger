# Bug report server

Saves what people send with **Report a bug** in the Live Editor: their message, their Steam ID, the versions and what they ticked: the latest crash dump, a snapshot of data, a vehicle file with its logic and microcontrollers. Nothing else about the sender is saved.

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

They are in `bug-reports` in your home folder on the server. Every Steam ID has a folder, and the reports in it are named after the time they arrived (UTC):

```
76561190000000000/2026-12-29_17-38-05.txt
76561190000000000/2026-12-29_17-38-05.dmp
```

The `.txt` is the message. The `.dmp` with the same name is there if a crash dump came with it, and its file date is when the crash happened. WinDbg and Visual Studio open it. Reports without a Steam ID go into `unknown`. The ID is what the editor says, so somebody who builds their own program could send another one.

```
ls ~/bug-reports/*
tail -n +1 ~/bug-reports/*/*.txt
```

To copy them to your PC: `scp -r you@51.81.86.64:bug-reports .`

## Everything in one spot, for Claude

`~/bug-reports/for-claude` holds every report once more, in a folder of its own with everything that came with it: message, versions, crash dump, snapshot, vehicle, logic and microcontrollers. `index.csv` lists them all, and a `README.md` in it explains the files. Copy the folder to your PC and give it to Claude:

```
scp -r you@51.81.86.64:bug-reports/for-claude .
```

A crash dump is the same file in both places and takes its space once. To get rid of a report, delete it in both.

## Good to know

* It takes at most 30 reports a minute, 61 MB for each (20 MB for a dump) and 5 GB in all. The numbers are at the top of the script.
* Version 2.4 of the editor sends only the message and the dump. That still works.
* `http` sends reports unencrypted. With a domain and a certificate, start it with `--cert` and `--key` and use an `https` address.
* Behind nginx, Apache or Caddy, those keep their own logs with addresses in them. Switch the log off for this site.

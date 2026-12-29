# 5. HTTP listeners

[Back to the overview](../README.md) | Previous: [How it works and its limits](4-How-It-Works.md) | Next: [Building and credits](6-Building-And-Credits.md)

There are two sides, each with its own listeners, requests, values and replies:

* **Server (addon)**: `server.httpGet(8080, "/data?players="..n)` in an addon's `script.lua`
* **Client (microcontroller)**: `async.httpGet(8081, "/data?speed="..s)` in a microcontroller's Lua block. Boards that run in the [MC creator](7-Microcontrollers.md#http-requests) send here too, without the game

Ports written as plain numbers are suggested: from the addons in your `%APPDATA%\Stormworks\data\missions` folder on the Server side, from the loaded vehicles on the Client side. If a port is on the wrong side, the tab says so, and **Move to** puts it on the other one.

The game sends both kinds of requests in exactly the same way, so they are told apart by port. If your addon and your vehicle use the same port, add it on both sides and give one of them a path, such as `/addon`. The other one gets the rest.

Each parameter gets its own live value and plot. A list such as `pos=1,2,3` is split into `pos[1]`, `pos[2]`, `pos[3]`. The reply text arrives in `httpReply(port, request, reply)`.

Listeners only accept connections from this PC. They are saved in `http_listeners.txt` next to the exe. Listeners from older versions start on the Client side. The newest 2000 requests per side are kept. If a port shows "port in use", close the other program (for example a Flask server) and it connects by itself.

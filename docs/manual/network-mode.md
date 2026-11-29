# Network mode: playing from a phone or tablet

piano-lab normally answers only the computer it runs on. **Network mode** lets phones, tablets and other computers on the same network use it too: the same web UI, from another screen. A phone on the music stand can change the volume and release while you play the keyboard.

It's off until you turn it on, and a device has to be **paired** before piano-lab answers it.

## Turning it on
1. On the computer piano-lab runs on, open the web UI, then **Settings** (the gear), and turn on **Network mode** under *Network*. The top bar shows **Network on** while it is.
2. The first time, **Windows Firewall** asks whether Node.js (which runs piano-lab's web server) may communicate on networks. **Allow private networks only**, and leave public networks unticked. That keeps piano-lab off café, hotel and other public Wi-Fi even if network mode is left on.
3. Your home network needs to be set as **private** in Windows (Settings → Network & internet → your Wi-Fi or Ethernet → *Network profile type*). Windows sets networks it hasn't seen before to public.

Turning network mode off closes every connection from other devices at once. Only the computer piano-lab runs on can turn it on or off.

## Pairing a device
1. On the computer, in **Settings → Network**, choose **Pair a device**. It shows a QR code, piano-lab's address on your network (e.g. `http://192.168.1.23:4440`) and an 8-digit code.
2. On the phone or tablet, **scan the QR code** with its camera. It opens piano-lab with the code filled in. Or type the address into its browser and enter the code.
3. Change the device's name if you like (it's how the device is listed on the computer), and tap **Pair**.

A code works once, for 5 minutes; **New code** gives another. After 10 wrong codes, pairing locks until you show a new code, so nobody can guess one.

If the computer is on more than one network (a VPN, or virtual adapters from WSL, Hyper-V or VirtualBox), the dialog lists each address, the likeliest first. Pick the one on the same network as the phone.

A paired device stays paired, even when piano-lab or the device restarts. It can do everything you can do on the computer, except decide who gets in: it can't turn network mode off, show pairing codes, or pair or unpair devices.

### Unpairing
**Settings → Network** on the computer lists the paired devices, with when each paired and was last seen. **Unpair** forgets one: it's disconnected at once, and has to pair again to come back. Unpair any device you've lost, given away or don't recognise.

## What this means for security
piano-lab is an instrument for your own network. In network mode, **it's as safe as the network it's on**. Here's what that means.

### What's encrypted, and what isn't
piano-lab's own traffic, between the phone and the computer, **isn't encrypted** (it's plain `http://`). On Wi-Fi, the Wi-Fi itself encrypts it between each device and the router:
- **WPA3** keeps each device's traffic private, even from other people who know the Wi-Fi password.
- **WPA2** (still the most common) protects it from people who *don't* know the password, but **anyone who knows the Wi-Fi password can read it**, and with some effort change it.
- On **open Wi-Fi** (no password), anyone nearby can.

Nothing piano-lab sends is private: notes, settings and device names. What matters is the **pairing token**, the long random secret a paired device sends with every request. Someone who reads it can use piano-lab as that device: play notes, change the volume and settings, and start recordings. It can't do anything else on your computer, and it can't pair more devices, unpair yours or turn network mode off.

### Whom you're trusting
With network mode on, you're trusting:
- **everyone who knows your Wi-Fi password** (on WPA2), and
- **every device on your network**: a smart TV, a guest's laptop. Any of them can reach piano-lab's pairing screen, though none can get in without a code shown on your computer.

piano-lab doesn't defend against a device on your network that floods it with connections. That's an accepted limit for a home instrument ([security.md](../security.md), G5).

### Making it safer
In order of effort:
1. **Turn network mode off when you're not using it.** One switch, and it remembers your paired devices for next time.
2. **Use WPA3** on your router if it and your devices support it (look for *WPA3-Personal*, or *WPA2/WPA3* mixed mode, which uses WPA3 for the devices that can).
3. **Give the computer and the phone a network of their own.** Turn on Windows' **Mobile Hotspot** (Settings → Network & internet → Mobile hotspot), join it from the phone, and pair over it: only the devices you let onto the hotspot can reach piano-lab, with a password you choose. Windows may treat the hotspot's network as public; if the phone can't reach piano-lab there, check the hotspot connection's profile in Windows Firewall.
4. **Or a separate network on your router** for the computer and phone. Note that **guest networks usually stop their devices reaching each other**, so piano-lab and a phone on the guest network often can't talk at all.
5. **Unpair devices you no longer use**, and check the list now and then: a device with an old *last seen* is one to remove.

Encrypting piano-lab's own traffic (HTTPS with a certificate of its own) is a possible later addition: [milestone-0.md](../plan/milestone-0.md#09-network-mode-and-pairing).

## For scripts and other programs
A script on another machine pairs through the web API and then sends its token as `Authorization: Bearer <token>`. See [web-api.md](../web-api.md#pairing).

## Where piano-lab keeps it
- `[server] listen` in `settings.toml` is `"network"` or `"local"`, as the switch sets it. Network mode stays on across restarts until you turn it off.
- `[server] port` (4440 by default) is read only when piano-lab starts. Changing it changes piano-lab's address, so paired phones' bookmarks stop working; it's only for when another program needs 4440.
- The paired devices are kept in `paired-devices.json`, next to `settings.toml`. It holds each device's name, when it paired and was last seen, and a hash of its token, never the token itself. Deleting the file (with piano-lab stopped) unpairs every device.

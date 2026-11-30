---
layout: post
title: "The reluctant oracle"
date: 2026-12-01
---

Sometimes you need an oracle (not the company: the give-it-input-get-correct-results kind) to black-box something you don't fully grasp, like the Windows API if you're Wine, or the SMB protocol if you're Samba. Static analysis is a finicky, slow, error-prone process, while black box is more straightforward and it SCALES fairly well (just mistreat multiple boxes in parallel): pick a box, don't look deep inside, everything else is allowed. Oh, you want to throw that box into a chasm to analyze the noise from distance? Fine. Detonate it? Do it!

Anyway, sometimes you are lucky: you find your oracle, you ask nicely, it collaborates, and you get your answers with little effort. Other times, the potential oracle does exist, but it just doesn't want to be one, it doesn't like you or your plan and would rather be left alone. That's when you leave the happy path and take a detour to the dark side, letting some bits of your inner Voldemort out to "fix" the problem. So you grab the stubborn oracle and lock it in a chest, inside a dungeon, and poke it with small spiky poles, just to ensure its full cooperation. Sometimes it tries to escape, so you may need to drag it back and bash it gently to remind it who's in charge, until it is "convinced" to do the work for you. Then you finally release it and go on your merry way, whistling, as if nothing happened.

In my case the unwilling candidate is wl.ko, Broadcom's closed/hybrid driver (depends on the version, on routers it's just closed). I was implementing support for the bcm43142 (LCN40) in my downstream fork of b43 and encountered a little problem: I have only one device! I got to capture wl talking to the card once with Linux's mmio tracer, but that only gives you a general guideline on the range of values that the hardware sends or receives, neither of which is very useful outside your precise device.

You can't reverse the bazillion formulas required to complete the calibration of the PHY and RADIO without multiple devices with different parameters, nor can you precisely track bit changes in RMW operations, or can you? In theory I could have changed the srom, with a real risk for the chip (or my system), but there's no way to hook the phy and radio! That's why I needed wl to give me the correct results for values of my choosing, so I could fully reverse it.

Hooking and injecting values at function boundaries is not a solution: wl likes its reads inline and does most of the math on the spot. I was running out of options, until I had this crazy idea. What if I built a qemu device model that:

- exposes a fake Broadcom wifi device to a guest running wl
- replays the whole capture
- perturbs some reads following a script
- and builds a perturbation table against the baseline (the original capture)?

Can't work, right? wl is a device driver, and drivers can be impatient: for all I knew it could have weird tricks to know if the hardware it's there or very tight timeouts on how long it's willing to wait for the phy before declaring it dead, and a qemu device model replaying a capture is not exactly a perfect simulator. On top of that, I had no idea which values it would accept, beyond a rough sense of the range. But whatever, let's try. I know nothing of qemu, except that it can fake devices: an Intel ethernet card, even an entire gpu, so a wifi chip should be easy (or at least doable). Maybe some qemu developers will take it personally, like "Noooo, please don't use it like this!", but it's too late: enter AI.

Me: dear AI would you please create a fake wifi device model for qemu and allow it to serve pre-scripted random bullshits to wl so that it is forced to respond correctly or die trying?

AI: &lt;debating the ethics of the user request&gt;

AI: &lt;debating if a kernel module can suffer or be harmed&gt;

AI (after some time): can't you just replace the wifi card?

Me: ...

AI: aye, I'm working on it

AI (much later): done, here's your device model and here's your script. It takes a file with the list of reads to perturb and the number of parallel instances to run.

How does a replay survive a driver that's being lied to? The device model knows nothing of the chip: it forwards BAR0, the vendor part of the config space and the passing of virtual time over a socket to a small Python board. The board doesn't play the capture back as one long tape: every register, and every index behind the PHY, radio and object data ports, gets its own queue of captured values, served in order, so wl can shuffle its accesses around and each register still gets its next value. When a queue runs dry, its last value comes again. The perturbation table then comes from comparing, register by register, the sequence of values wl writes against the baseline's, run a few times to weed out what the guest kernel randomizes, like the DMA rings' addresses.

1 hour later and some 400 reads perturbed. IT WORKS! Turns out I didn't need to be fast: under TCG with -icount the guest's clock counts instructions, and while wl waits for the board no instruction runs, so as far as wl knows the hardware answers instantly. It only works half of the time, though: the other half wl complains about out-of-range or corrupted values and dies a painful death. At least it doesn't hang: before trying, I had the good sense to leave the polling reads alone, since a perturbed poll would just spin forever. But where it worked, I now have multiple datapoints to reverse the whole thing. 
Just some quick examples, each row is one perturbed read (`reg@n` being the n-th read of that register) and the downstream write it changed:

| read | baseline | perturbed | written reg | baseline → perturbed |
|---|---|---|---|---|
| phy:0x473@1 | 0xb4 | 0x47 | PHY 0x0455 | 0x1d9a → 0x1d63 |
| phy:0x473@1 | 0xb4 | 0x1c9 | PHY 0x0455 | 0x1d9a → 0x1e24 |
| phy:0x6b7@1 | 0x3 | 0x13 | PHY 0x0455 | 0x6031 → 0x6034 |
| phy:0x6ba@1 | 0xf53 | 0x2653 | PHY 0x053e | 0x400 → 0x1000 |
| radio:0x293@1 | 0x7271 | 0x722f | RAD 0x0093 | 0x7111 → 0x711f |

Even five rows tell something useful: the value written to PHY 0x455 moves by about half the delta of PHY 0x473 (−0x6d → −0x37, +0x115 → +0x8a).

I hope to have it working soon. The device model (qemu/) and the script that generates the perturbation table (pmap/) are in [b43-tools](https://github.com/aleferri/b43-tools), on the vchip branch. The shenanigans will continue until morale improves. See you next time

# Tabler controller icons

The controller masks in `src/platform/tabler_icons.h` are derived from Tabler
Icons, copyright Paweł Kuna, under the MIT licence in `LICENSE`. RiftDeck
vendored the source SVGs from Tabler revision
`273b383392db26a84eca0046df405c438fae47fa` and generated its atlas in commit
`c4ffe5b6f`. The inspected local RiftDeck checkout was
`c1828727dd6353bf91d2322a7a4df748787f3320`; its
`wadsrc/static/textures/rdtabler.png` SHA-256 was
`d5dfd81ef0031a91d979164e54c0912f7b1d7056462525c2f6539bef1c54c5d6`.

The header contains only atlas cells 0, 2, 3, 11, 13 and 14: current-location,
hand-click, refresh, player-pause, check and arrow-back-up respectively. Each
96-pixel RGBA cell was downsampled to 48 pixels with Pillow LANCZOS and its
alpha channel embedded as a C array. Wolf3D uses refresh for weapon cycling;
RiftDeck's separate custom weapon-switch icon was not copied because its
specific licence was not established. The moving joystick and directional pad
remain native SDL drawings. No RiftDeck GPL-3 controller code was copied.

The licence is also included at `assets/notices/tabler-icons.txt` for the
Android package. Any other binary distribution using these icons must include
the same licence and copyright notice. The original-standalone distribution
manifest remains default-deny; this addition does not approve a release.

`assets/controller-icons.png` contains the same six 48-pixel alpha masks
from `src/platform/tabler_icons.h`, assembled horizontally with white RGB for
the Android configuration preview. It contains no custom RiftDeck weapon icon.

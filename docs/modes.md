# Modes

What each supported mode is, how it works, and where
it came from. History follows the project's own
account; technical details match the code.

## JT65

Sixty-five-tone MFSK for Earth-Moon-Earth and other
extreme paths. Transmissions alternate 63 sync
symbols with 63 data symbols carrying a
Reed-Solomon (63,12) codeword over 72-bit
callsign-oriented messages. The one-minute
transmit/receive periods come in submodes A, B,
and C with widening tone spacing. Library:
`jt65code`, `jt65sync`, `jt65demod`, `jt65decode`,
`jt65sub`, `jt65slot`.

Joe Taylor K1JT released JT65 in 2003 and it
became the moonbounce standard, bringing EME
within reach of single-Yagi stations. Steve
Franke K9AN later contributed the soft-decision
decoder for its Reed-Solomon code.

## JT4

Four-tone FSK with a sync vector for EME and
microwave work. Frames of 206 symbols carry a
constraint-length-32 convolutional code with
sequential decoding; submodes A through G span
widening tone spacings for wider Doppler spreads.
Library: `jt4code`, `jt4sync`, `jt4demod`,
`jt4decode`, `jt4slot`.

JT4 dates from the early WSJT suite of the
2000s, designed by K1JT alongside JT65 for paths
where JT65's narrow spacing cannot cope.

## Echo

EME echo measurement rather than a contact mode:
it detects a station's own lunar echoes and
reports Doppler shift, spread, and signal level.
EchoCall adds callsign identification as six
sequential tones. Library: `echocode`,
`echodecode`, `echoslot`.

Echo is one of the original WSJT modes by K1JT,
built for testing EME capability before
attempting two-way contacts.

## WSPR

Four-tone FSK beacons that probe propagation
with very low power. Two-minute transmissions of
162 symbols carry 50-bit messages (callsign,
grid, power) under a convolutional code with
sequential decoding, occupying about 6 Hz.
Library: `wsprcode`, `wsprsync`, `wsprdemod`,
`wsprdecode`, `wsprslot`.

K1JT released WSPR in 2008; K9AN contributed its
coding. Its worldwide receiver network reports
heard beacons to a central database, mapping
live propagation.

## JT9

Nine-tone FSK for LF, MF, and HF weak-signal
work. Eighty-five symbols (69 data plus 16 sync)
carry convolutionally coded messages in
transmit/receive periods from one to thirty
minutes; the fast submode is about 16 Hz wide.
Library: `jt9code`, `jt9sync`, `jt9demod`,
`jt9decode`, `jt9slot`.

K1JT introduced JT9 in 2013 with the WSJT-X
rewrite, aiming for the narrowest practical
bandwidth per contact.

## MSK144

Minimum-shift keying at 2000 baud for meteor
scatter. Frames of 144 bits last 72 ms so whole
messages fit inside brief meteor pings; a
40-bit short format covers contest exchanges.
An LDPC (128,90) code with CRC-13 protects both.
Library: `msk144code`, `msk144sync`,
`msk144demod`, `msk144lpd`, `msk144spd`,
`msk144slot`.

K9AN and K1JT introduced MSK144 in the summer
of 2016 and described it in QEX the next year.
It descends from the experimental JTMSK mode and
quickly became the worldwide meteor-scatter
standard.

## FT8

Eight-tone Gaussian FSK for fast weak-signal
contacts. Fifteen-second slots carry 79 symbols
(58 data plus 21 sync) with 77-bit messages
under LDPC coding with CRC. Library: `ft8code`,
`ft8sync`, `ft8demod`, `ft8decode`, `ft8ap`,
`ft8sub`, `ft8slot`.

K9AN and K1JT released FT8 in 2017; within two
years it was the most popular digital mode on
the amateur bands.

## FT4

Four-tone Gaussian FSK in the FT8 family,
trading sensitivity for speed. Frames of 103
symbols run on 7.5-second cycles for
contest-style rapid exchanges with the same
77-bit message set. Library: `ft4code`,
`ft4sync`, `ft4demod`, `ft4ap`, `ft4sub`,
`ft4slot`.

K9AN and K1JT released FT4 in 2019 as the
contest-oriented sibling of FT8.

## JS8

Keyboard-to-keyboard conversation on FT8-style
eight-tone FSK. Seventy-nine symbols (58 data
plus 21 sync) carry 12-character frames under an
LDPC (174,87) code with CRC-12; submodes A, B,
C, E, and I span symbol rates for varying
conditions. A Varicode text layer with directed,
heartbeat, compound, and data frames, huffman
and word compression, and callsign matching
turns typed text into frame sequences. Library:
`js8code`, `js8demod`, `js8frame`, `js8framer`,
`js8ldpc`, `js8match`, `js8msg`, `js8slot`,
`js8sync`, `js8text`, `js8tx`.

Jordan Sherer KN4CRD proposed the mode in 2017
as long-form QSOs on the FT8 protocol and
released JS8Call in 2018, combining FT8's
weak-signal robustness with a messaging and
network protocol layer.

## FST4 and FST4W

Four-tone Gaussian FSK for LF and MF. Frames of
160 symbols carry an LDPC (240,101) code with
CRC-24; transmit/receive periods run from 15 to
1800 seconds in submodes A through D. With
WSPR-like messages the designation becomes
FST4W with a (240,74) code. Library: `fst4code`,
`fst4sync`, `fst4demod`, `fst4decode`,
`fst4wdecode`, `fst4ap`, `fst4slot`.

K9AN, Bill Somerville G4WJS, and K1JT
introduced FST4 in the WSJT-X 2.3 betas of
September 2020 for low-data-rate work below the
broadcast band.

## Q65

Sixty-five-tone FSK for minimal contacts over
fading paths: tropospheric and ionospheric
scatter, rain scatter, and EME. Eighty-five
symbols carry a QRA block code; periods run 15
to 300 seconds in submodes A through E with
widening tone spacing for wider Doppler spread.
Library: `q65ap`, `q65code`, `q65decode`,
`q65slot`, `q65sync`.

K1JT introduced Q65 in WSJT-X 2.4.0, first in
release candidates from December 2020 and
generally available in May 2021. It has largely
taken over the paths JT65 once owned.

## JTTY

Keyboard-to-keyboard conversation in the RTTY
tradition with modern weak-signal performance.
Frames of 59 four-tone Gaussian FSK symbols (13
sync plus 46 data from 34 payload bits and a
12-bit CRC) stream continuously as text is
typed instead of fixed transmit/receive periods.
Library: `jttycode`, `jttyfec`, `jttysync`,
`jttydemod`, `jttydecode`, `jttyslot`, `jttyrx`.

The WSJT team offered JTTY in 2026 as a
replacement for RTTY, first in the WSJT-X 3.2
release candidates with development continuing
through the 3.3 betas. K9AN contributed its
coding.

## People

- Joe Taylor K1JT: physicist and Nobel laureate
  who created WSJT in 2001 and leads WSJT-X;
  original design of most of the modes above.
- Steve Franke K9AN: co-developer of the modern
  codes, WSPR, MSK144, FT8, FT4, FST4, and JTTY.
- Bill Somerville G4WJS (SK): core developer
  from 2013 to 2021; user interface and release
  engineering.
- Jordan Sherer KN4CRD: created JS8Call,
  adding keyboard chat and a messaging layer to
  FT8-style modulation.
- An international volunteer team continues
  development, including Nico Palermo IV3NWV,
  Uwe Risse DG2YCB, and Brian Moran N9ADG.

## Sources

- [WSJT-X history and people](https://wsjtx.github.io/wsjtx/index.html)
- [WSJT-X about page](https://wsjtx.github.io/wsjtx/about.html)
- [FST4 quick-start guide](https://jl1jvt.cocolog-nifty.com/blog/files/fst4_quick_start.pdf)
- [Q65 quick-start guide](https://www.dxzone.com/qtc/wp-content/uploads/2021/02/Q65_Quick_Start2.pdf)
- [MSK144 background](https://coheraradio.com/signals/msk144)
- [JTTY introduction](https://machamradio.com/blog/2026/12/02/wsjt-x-adds-jtty-a-new-keyboard-mode-for-rtty-style-contesting/)
- [JS8Call user guide](https://js8call.com/JS8Call-improved/d6/d14/md_docs_2user__guide_2JS8Call__User__Guide.html)
- [WSJT software history](https://en.wikipedia.org/wiki/WSJT_(Amateur_radio_software))

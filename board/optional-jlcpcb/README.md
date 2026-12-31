Only needed if you choose JLCPCB. Every other assembler should use `../manufacturing`.

- `CPL-RevD-JLCPCB.csv` uses JLCPCB's rotation rules, not KiCad's. 14 parts are turned (`U2` `U3` `U4` `U10` `U11` `U12` `D1` `D2` `D3` `J2` `J3` `LED1` `LED2` `LED3`) and `U4` is moved 3.81 mm to JLCPCB's centre point. Checked against their placement preview on 31 Dec 2026. Do not use this file with another assembler.
- `AE1`, `J1` and `SW1` had no stock, so their rotations have not been checked in the preview.
- Substitutes used here (same size): 100 nF is Murata GCJ188R71H104KA12D, `C36` GCJ188R71H224KA01D, `C42` GCJ188R71H473KA12D, `C14` GRJ188C70J475KE11D (6.3 V, on the 3.3 V supply only), `D3` BAT54WS-7-F, `LED2` XL-1608SYGC-06, `LED3` XL-1608UBC-04.
- `AE1`, `J1`, `SW1` and `C41` had no stock on 31 Dec 2026: pre-order them (C3284518, C25824742, C2915171, C2169885) and wait for them to arrive before ordering boards. `J1` is the connector without its gasket: buy the USBTJ-04 gasket separately. Do not swap `SW1` for EVQP2B02B: it has an extra ground terminal.
- `C41` is the design's own flexible-end part (TDK C1608X5R1C475K080AE, 16 V). It is pre-order only at JLCPCB (C2169885, minimum 30). Do not use the 6.3 V `C14` part here: this supply is about 5 V.
- `U4` (antenna) and `J1` overhang the short edges on purpose. The quote page does not save the remark box, so paste this into "PCB Remark" just before adding to the cart: `Please add rails on the two long sides only. U4 (antenna) and J1 (USB) overhang the short edges on purpose. Do not move them.`

# Vietinis gas bandymas

Hardhat 31337, Git b4919b7, 2026-12-16T18:56:27.805Z.
Nauja sutartis, 3 vietos, vienas pirkėjas, vienas panaudotas bilietas. Komanda `npm run gas`.

| Funkcija | Pakeitimas | gasUsed | Transakcija |
|---|---|---:|---|
| openSales() | Created → Sales | 44484 | 0x3e8b102418956ce5c6ba8dc81667326104e0c3aef94bc44caefc7e650fbedd0e |
| buyTicket() | Naujas bilietas, sold + 1, ETH į sutartį | 70111 | 0xdbc7599d8a47d29f2fd371e6ff40b76f5a6845980f84a259cdfd6b2d9245e9c2 |
| openGates() | Sales → Entry | 29874 | 0xde05bb9eda8396088965511b812e2c9c689f16dd21daf99de0dfd6e9c19e3d0f |
| checkIn() | Valid → Used | 30840 | 0x5b7242e90303b84ff2a195a21bca68328964131bf72c6898237b245ebfd9fb6e |
| finishEvent() | Entry → Finished | 27408 | 0xa4ba7baafa8abd2b2cd145f3998cdaae1f0b5b624caca0fade22f634c95aaa09 |
| withdraw() | withdrawn = true, ETH organizatoriui | 56892 | 0x28996ab400b4db8f9b0e78c6d008e3592d6ba6bcd161b112ac3dc827048b08f5 |

Pirkimo mokestis yra 70111 × 853640272 = 59849573110192 wei. Bilietui papildomai pervesta 10000000000000000 wei.

Pirmas pirkimas įrašo bilietą ir padidina parduotų bilietų skaitiklį nuo nulio. Įleidimas pakeičia jau įrašytą bilieto būseną. Pajamų išmokėjimas papildomai atlieka ETH pervedimą. Šie skirtingi atminties įrašai ir išoriniai kvietimai turi skirtingas gas sąnaudas.

price() per eth_call grąžino 10000000000000000 wei. Bloko aukštis liko 1. Mazgas vietoje įvykdė skaitymą, transakcija nepateikta ir naudotojui tinklo mokesčio nėra.

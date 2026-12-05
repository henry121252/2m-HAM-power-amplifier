# RF power amplifier for 2m HAM band

*V1.0 completed October 25th, 2026*

A 4W PA for transmitting on the 2m band, centered around the AFT05MS004NT1.

<img src="attachments/IMG_1083.jpg" width="600" alt="Finished amplifier">


## Specifications

* **Transistor:** AFT05MS004NT1 LDMOS
* **Operating band:** 144-148MHz
* **Amplifier class:** AB
* **Quiescent bias:** 100mA
* **Input VSWR:** ~1.1 @ 146MHz
* **Input drive power:** ~35mW (+15.4 dBm)
* **Max power out:** ~4W (+35.4dBm) @ 146MHz with 35mW in (4.5dB compression) 
* **Small signal gain:** ~25dB @ 146MHz
* **Drain efficiency:** 55% @ 3W out 146MHz
* **PCB:** 2-Layer custom PCB with embedded copper coin manufactured at home
* **Power supply:** LMR51420XDDCR buck converter w/ shielded inductor supplies 7.5V to the LDMOS drain with any Vin from +7.5V to +25V

## Architecture

<img src="attachments/Screenshot 2026-11-17 220947.png" width="600" alt="Amplifier schematic diagram">

* **Power stage:** The amplifier uses a single stage, common source Class AB topology built around the AFT05MS004NT1 LDMOS, biased at a quiescent drain current of 100mA from a 7.5V supply. An adjustable dc bias with thermal compensation is applied to the gate through a 1kΩ resistor. Drain power is fed through an RF choke of 220nH, bypassed with multi-value decoupling capacitors to present a low impedance RF ground across VHF and lower frequencies.
  
* **Impedance matching networks:** At 145MHz, the AFT05MS004NT1 datasheet specifies an optimal Zsource of 9.05+j12.43Ω to match its input impedance to 50Ω. This was done with a 47pF generator side shunt capacitor and a 24nH series inductor in an L-network. To match its output to 50Ω, the transistor requires a load impedance of 2.54-j0.54Ω. This results in a very large impedance transformation, and the resulting matching stage is very sensitive to component tolerances. I arrived at a pi-network design: 15pF generator shunt capacitor, 12nH series inductor, 100pF load side shunt capacitor. This matching networks also acts as a low pass filter, helping to reconstruct the original waveform of the input.

<img src="attachments/IMG_1073.jpg" width="600" alt="VNA measurements on 12nH inductor">

## Challenges

* **Amplifier stability:** Wideband RF LDMOS devices such as the AFT05MS004NT1 exhibit high gain well below their rated VHF/UHF operating range, making the transistor prone to self-oscillation. Good layout practice along with a 3.3Ω attenuator pad at the gate was used to prevent this oscillation.

* **Output matching:** Designing matching networks for a 2-layer homemade RF board was challenging because the AFT05MS004NT1 requires very low terminal impedances, notably the 2.5Ω load impedance at the drain represents roughly a 20:1 impedance transformation ratio to 50Ω. At VHF, even 1-2nH of unmodeled lead or trace inductance shifts the match noticeably. For fine tuning, values were refined by VNA measurements on a board with identical trace parasitics. A previous matching network had a much larger 330pF generator side shunt capacitor and, while numerically matched, the resulting RF output was only ~1.5W. The low 15pF generator side shunt capacitance stops high currents from travelling through the shunt and loading down the drain, resulting in the expected 5W output.

<img src="attachments/S11 S21 trimmed.png" width="600" alt="VNA measurements showing S11 and S21 from 144MHz to 148MHz with a 40dB output attenuator">

* **Input matching:** The input matching was tricky due to the rather long 50Ω trace leading into the matching network from the input port. Initial calculations were made for an L network with a source impedance of 9.05+j12.43Ω giving a generator side shunt capacitor of 39pF and a series inductor of 38nH. In practice, this network had an input VSWR of ~3.6 and required fine tuning. The final network of 47pF generator side shunt capacitor and 24nH series inductance gives an input VSWR of 1.124 at 146MHz.
  
* **Thermal interface:** Because the AFT05MS004NT1 dissipates up to 2.5W and comes in SOT-89, a very small SMD package, it requires the board to have a thermally conductive channel to dissipate heat. With a home made PCB, in-pad thermal vias are very difficult. Instead I modeled a rectangle underneath the source of the AFT05MS004NT1 to be cut out and replaced with a custom milled copper rectangle. The top and bottom of the copper was soldered to the ground plane, and the bottom solder is milled flat with the board to achieve an excellent thermal interface from the heatsink to the LDMOS. This process also results in quite a bit of solder on the front of the board.

<img src="attachments/Screenshot 2026-11-17 221152.png" width="800" alt="PCB layout in KiCad">

* **Thermal compensation:** As the device claims to dissipate 2.5W at maximum output, I decided temperature compensation was necessary for the quiescent bias of the amplifier. As the temperature of the LDMOS goes up, its gate threshold voltage goes down. In the event that the transistor were to heat up, it would draw even more power and heat up more, thermal runaway. The AFT05MS004NT1's gate threshold voltage drops at approximately 2.2mV/°C. To achieve thermal compensation I summed my adjustable DC bias with the voltage drop of a BAS16W diode located on the same thermal interface as the LDMOS. The BAS16W diode drop decreases at about 1.9mV/°C, so the summing amplifier has 1.245x gain to bring that just above the negative temperature coefficient of the LDMOS gate.
  
* **Switching converter on an RF board:** Any RF amplifier needs a very solid, noise free power supply. Achieving this with a switching converter requires very careful layout and part selection to avoid interference with the RF components. Switching loops were made as small as possible and decoupling capacitors placed very tightly with good ground plane continuity. A shielded inductor was used to minimize radiated emissions from the converter. To minimize any remaining ripple on the supply, the +7.5V goes through a pi low pass filter, achieving ~40dB reduction in the fundamental switching frequency.

## Power measurement

<img src="attachments/IMG_1213.jpeg" width="600" alt="RF power meter">

* Determining output power on an RF amplifier requires a precisely calibrated meter at the desired frequency. Initially, a Siglent SDS1202XE was used to find the VPP of the amplifier's output into a 50 ohm dummy load with 16mW in. The oscilloscope showed 45VPP, corresponding to 5W out. I knew this could not be right since my amplifier was only consuming 5.6W, and the maximum possible efficiency of a saturated class AB amplifier is 78.5%. Knowing the oscilloscope measurement was off, I set out to create a much more accurate RF power meter.

* The resulting design is a diode detector using an external 50Ω dummy load. It contains two series BAS70 for up to -140V reverse bias. The rectified voltage is filtered by two 1nF capacitors, and divided by a 10MΩ | 910kΩ voltage divider, corresponding to +3V3 at the divided voltage for ~16W input. This goes into an MCP6007 buffer to lower the output impedance, making measurement more stable. The divider is necessary because this voltage goes into a CH32V203F8P6 GPIO for ADC, and it can only handle up to +3V3. The CH32 then displays all relevant parameters, voltage at the GPIO, calculated Vpk, absolute calculated power, and logarithmic power.

* A pair of 100Ω resistors in parallel prevent VHF from shorting straight to ground through the 1nF shunt on startup, as to avoid blowing the BAS70 with a sudden burst of RF.

<p>
  <img src="attachments/Screenshot 2026-12-03 134306.png" width="600" alt="Power meter schematic">
  <img src="attachments/Screenshot 2026-12-03 134331.png" width="400" alt="Power meter layout">
</p>

* Since the detector works based off peak voltage, a DC source can be used to calibrate the meter. Small tweaks were made to the calculation until the stated power matched the calibration input across the entire dynamic range of -10dBm to +42dBm.

* Because the filter capacitors discharged by the 10.91MΩ to ground, the diodes current stays in the microamp range at high power and drops into the nanoamp range at low power. Because a diode's current-voltage relationship is exponential, lowering the operating current reduces the forward drop by roughly 60mV per decade per diode. Even when the RF peak drops below 0.82V (2 * 0.41V (2x BAS70 1mA forward voltage)), the I-V characteristics still allow more current to flow on positive half cycles than negative ones, allowing the device to measure very low power.

* Measurements of the power amplifier after meter calibration reveal 3W out with 16mW in, corresponding to 2.3dB compression. With 3W out and 5.6W in, the efficiency of the amplifier is approximately 55%.

<p>
  <img src="attachments/IMG_1209.jpeg" width="400" alt="Amplifier power measurement">
  <img src="attachments/IMG_1210.jpeg" width="400" alt="Meter screen during amplifier measurement">
</p>

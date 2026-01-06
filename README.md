# SPIEther Network Driver for ENC28J60
SAS/C driver for SPIder clockport device. This driver provides a SANA2 network driver for the ENC28J60 device. 
Driver is written as a New Style Device and can be queried for all supported interfaces. 

This code uses original Amiga code developed by Mike Stirling (https://github.com/mikestir/k1208-drivers/tree/master) and changed in places by me to extend capabilities.
SPI functions are copied from Niklas Ekström's https://github.com/niklasekstrom/amiga-par-to-spi-adapter/tree/spider/spi-lib-spider.

## Setup
Wire the following together from SPIder to ENC28J60.
```
5V  -> VCC
GND -> GND
IO16 -> SO
IO17 -> CS
IO18 -> SCK
IO19 -> SI
IO21 -> INT
IO29 -> RESET (optional)
```

## Installation
Copy the **spiether.device** to **DEVS:Networks**.
Roadshow setup needs a NetInterfaces file, where the example in the LHA package can be used to raise the SPIEther interface. 
A final file is needed if using SPIder on a clockport splitter. A Devs:spisd-spider.config file should define the clockport used. See example file in the LHA archive.

## Building
Run **smake all** in the root directory. This invokes a Debug and Release build of the driver and supporting binaries.
smake will generate an lha package, which will have a release copy of the spiether.device. 

Requires [spiderdev library](https://github.com/AidanHolmes/spiderdev) building and installing in a lib directory alongside spiether. You can change this in the makefile but expected
locations are as follows:
```
/lib/spiderdev/
/spiether/
```

Building in GCC or VBCC will require changes to macros defining assembly functions and register references. This is not yet supported.

## Use at your own risk
Installation of clockport devices should be done with caution. Check all appropriate documentation before installation and usage.
Wiring pins from SPIder also requires care and caution. Check and check again all pins before powering on the Amiga. 
All components come with a risk of damage or loss of data. There are no warantees or guarantees against loss of data or damage to hardware or any other losses incurred setting up or using this device driver.
The user proceeds at their own risk and should seek expert help and advice if unsure of what to do or does not have the required experience setting up hardware and software on the Amiga and SPIder device.
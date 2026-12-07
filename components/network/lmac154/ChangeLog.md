# change log on lmac154 module

## 2026/10/12
- Version: 1.8.1
- Changes
  - add scheduled receive window: `lmac154_enableRxTimed` and `lmac154_disableRxTimed`.
  - changes semantics `base_time + delay_time` of `lmac154_tx_timing_t` to the sfd on-air moment.

## 2026/09/08
- Version: 1.7.13
- Changes
  - restart RX after receiving a multicast / no-ACK-request frame, so the receiver reopens immediately when rx-on-when-idle is expected.

## 2026/09/02
- Version: 1.7.12
- Changes
  - deliver beacon frames without destination addresses to registered stacks.
  - transmit on the channel requested by the caller (txParam tx_channel), restoring multi-channel active scans.

## 2026/08/25
- Version: 1.7.11
- Changes
  - honor software frame pending bit

## 2026/08/06
- Version: 1.7.10
- Changes
  - BL702L: fix BL702L private rate hardware ack receive issue

## 2026/08/05
- Version: 1.7.9
- Changes
  - BL702: correct BL702 monitor timeout calculation

## 2026/06/09
- Version: 1.7.8
- Changes
  - BL618DG: update debug and nbr functions

## 2026/05/08
- Version: 1.7.7
- Changes
  - Add CSL IE generation, enh-ack, debug traces and build fixes

## 2026/04/20
- Version: 1.7.6
- Changes
  - Aligning monitor function implementation across multiple platforms

## 2026/04/20
- Version: 1.7.5
- Changes
  - enh-ack timing and tx/rx state improvements

## 2026/04/14
- Version: 1.7.4
- Changes
  - refactor and enhance frame parsing and multi-platform restructure

## 2026/03/30
- Version: 1.7.3
- Changes
  - Add stack_idx parameter to support multiple 802.15.4 instances
  - Simplify callback function signatures by using stack_idx
  - Update both regular and interrupt callback functions

## 2026/02/04
- Version: 1.7.2
- Changes
  - BL618DG: fix compile error

## 2026/01/22
- Version: 1.7.1
- Changes
  - Re-org the code for dual stack operation

## 2025/12/06
- Version: 1.6.17
  - Add API to set/get coex priority

## 2025/11/25
- Version: 1.6.16
- Changes
  - BL702: Add a protection to send a frame.

## 2025/9/17
- Version: 1.6.15
  - BL616: Remove unspported API

## 2025/9/11
- Version: 1.6.14
- Changes
  - BL702/BL702L: Record timestamp of rx done isr for monitor handling.

## 2025/4/25
- Version: 1.6.13
- Changes
  - BL702: Parse recieved packets and drop packets with wrong destination for standard 2015 enabled

## 2025/3/12
- Version: 1.6.12
- Changes
  - BL616: Apply TX power limit with channel and country code if phyrf lib supported

## 2025/2/8
- Version: 1.6.11
- Changes
  - Put nbr & fp table search function in  RAM

## 2024/12/13
- Version: 1.6.10
- Changes
  - BL616: Improve large network stability
  - BL702L: Improve large network stability and APIs to backup registers for sleep device

## 2024/11/18
- Version: 1.6.9
- Changes
  - BL616: Improve tx abort for ack transmition
  - BL702L: Improve tx abort for ack transmition

## 2024/10/25
- Version: 1.6.8
- Changes
  - BL616: Parse recieved packets and drop packets with wrong destination for standard 2015 enabled
  - BL702L: Parse recieved packets and drop packets with wrong destination for standard 2015 enabled

## 2024/09/05
- Version: 1.6.7
- Changes
  - BL616: Add more interfaces and log module

## 2024/7/18
- Version: 1.6.6
- Changes
  - BL616: Improve tx/rx stablity 

## 2024/6/3
- Version: 1.6.5
- Changes
  - BL702: Add register header files

## 2024/5/27
- Version: 1.6.4
- Changes
  - fix register setting for rx on when idle
  - BL702L: correct TX PPDU register to get PPDU length

## 2024/5/23
- Version: 1.6.3
- Changes
  - fix to recieve enh-ack
  - fix to send the wrong data at 125 byte

## 2024/4/25
- Version: 1.6.2
- Changes
  - Correct rx onoff state when idle for BL616 platform

## 2024/4/25
- Version: 1.6.1
- Changes
  - Adjust structure to seperate hardware platform
  - Add BL702L platform support
  - Add BLE-M154 co-exist support on BL616 platform
  - Add TX power set/get on BL616 platform


# VCSEC proto excerpt — TPWheelUnitInfo and TPDataRequest

Source gist: https://gist.github.com/erwin314/35bb88119ceef3ad3c1c24df1f6641e2
Revision: `9407e8d037bec246aa148912febf573c6bff46cc` (committed 2022-04-02)
Fetched: 2026-11-27 (raw file `VCSEC.proto`)

Provenance stated in the file itself: "Made by Tesla Motors / Pulled by Arch
from the Android app, version: 4.4.4-847". That is a phone-app version, not
sensor firmware; field numbers are a hypothesis until a live reply is captured.

Excerpt (verbatim, only the TPMS-relevant messages):

```proto
message TPData {
    sint32 temperature = 2;
    int32 pressure = 1;
}

enum TPDataRequest_E {
    TP_DATAREQUEST_NONE = 0;
    TP_DATAREQUEST_PRESSURE_TEMPERATURE = 1;
    TP_DATAREQUEST_NEW_SENSOR_INFO = 2;
    TP_DATAREQUEST_WHEEL_ROTATION_DIRECTION = 3;
}

message TPWheelUnitInfo {
    bytes MLXAppCRC = 2;
    bytes TIAppCRC = 1;
    uint32 batteryVoltage_mV = 3;
}

message ToTPWheelUnitMessage {
    TPDataRequest_E TPDataRequest = 35;
    TPNotifyTrackerCommand_E TPNotifyTrackerCommand = 37;
    GenealogyRequest_E genealogyRequest = 31;
    ResetTrackerCommand resetTrackerCommand = 36;
    SetTPConfigration setTPConfiguration = 38;
    SleepManagerRequest sleepManagerRequest = 32;
    UpdaterCommand updaterCommand = 30;
}
```

Notes:

- `TPWheelUnitInfo` field numbers: `TIAppCRC = 1`, `MLXAppCRC = 2`,
  `batteryVoltage_mV = 3`. The battery field is `uint32` millivolts.
- `ToTPWheelUnitMessage.TPDataRequest` is field 35 of the message a car sends
  to a wheel unit; the reply arrives as an indication.
- Upstream research (anufryieu/tesla-tpms-ble@dd5cd70) places the request on
  characteristic `0212` and the reply on `0213`; the exact VCSEC framing,
  signing and session state around the request remain unknown.
- Nothing in this excerpt authorises an active connection. In this repository
  these bytes are used only as a synthetic schema round-trip fixture; any live
  use requires explicit approval.

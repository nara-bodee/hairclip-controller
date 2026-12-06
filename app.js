// ======================================================
// BLE CONFIG
// ======================================================

const SERVICE_UUID =
  "c7a10001-6c9e-4d5d-a001-123456789abc";

const CHARACTERISTIC_UUID =
  "c7a10002-6c9e-4d5d-a001-123456789abc";


// Firmware 1.2.0+: binary GIF upload
const GIF_DATA_UUID =
  "c7a10003-6c9e-4d5d-a001-123456789abc";


// ต้องตรงกับ GIF_MAX_BYTES ใน firmware
const GIF_MAX_BYTES =
  32 * 1024;


const GIF_MAX_WIDTH =
  240;

const GIF_MAX_HEIGHT =
  135;


// ข้อมูลต่อ packet (header 5 bytes)
const GIF_CHUNK_SIZE =
  180;


// หน้าเว็บอ่าน State ทุก 30 วินาที
const AUTO_REFRESH_INTERVAL =
  30000;


// ======================================================
// BLE STATE
// ======================================================

let device =
  null;

let characteristic =
  null;

let gifCharacteristic =
  null;


let isConnecting =
  false;

let manualDisconnect =
  false;


let autoRefreshTimer =
  null;


let bleQueue =
  Promise.resolve();


// ======================================================
// RUNTIME UI
// ======================================================

let runtimeActiveUI =
  false;


let runtimeServerSeconds =
  0;


let runtimeLastSyncTime =
  Date.now();


let runtimeClockTimer =
  null;


// ======================================================
// ELEMENTS
// ======================================================

const connectButton =
  document.getElementById(
    "connectButton"
  );


const sendButton =
  document.getElementById(
    "sendButton"
  );


const messageInput =
  document.getElementById(
    "messageInput"
  );


const scrollToggle =
  document.getElementById(
    "scrollToggle"
  );


const displayToggle =
  document.getElementById(
    "displayToggle"
  );


const statusText =
  document.getElementById(
    "statusText"
  );


const statusBadge =
  document.getElementById(
    "statusBadge"
  );


const characterCount =
  document.getElementById(
    "characterCount"
  );


const log =
  document.getElementById(
    "log"
  );


const iconButtons =
  document.querySelectorAll(
    ".icon-button"
  );


// ======================================================
// BACKGROUND
// ======================================================

const backgroundSwatches =
  document.querySelectorAll(
    ".bg-swatch"
  );


const backgroundColorInput =
  document.getElementById(
    "backgroundColorInput"
  );


const backgroundValue =
  document.getElementById(
    "backgroundValue"
  );


// Firmware 1.1.0+ รายงานสีพื้นหลังใน state
// Firmware เก่าจะเอา "BG:..." ไปแสดงเป็นข้อความ
// จึงต้องปิดปุ่มไว้จนกว่าจะรู้ว่ารองรับ
let backgroundSupported =
  false;


// ======================================================
// PIXEL GIF
// ======================================================

const gifStatus =
  document.getElementById(
    "gifStatus"
  );

const modeTextButton =
  document.getElementById(
    "modeTextButton"
  );

const modeGifButton =
  document.getElementById(
    "modeGifButton"
  );

const gifPreviewBox =
  document.getElementById(
    "gifPreviewBox"
  );

const gifPreview =
  document.getElementById(
    "gifPreview"
  );

const gifPreviewHint =
  document.getElementById(
    "gifPreviewHint"
  );

const gifInfo =
  document.getElementById(
    "gifInfo"
  );

const gifFileInput =
  document.getElementById(
    "gifFileInput"
  );

const gifUploadButton =
  document.getElementById(
    "gifUploadButton"
  );

const gifProgress =
  document.getElementById(
    "gifProgress"
  );

const gifProgressFill =
  document.getElementById(
    "gifProgressFill"
  );

const gifDeleteButton =
  document.getElementById(
    "gifDeleteButton"
  );


// Firmware 1.2.0+ และเจอ GIF characteristic
let gifSupported =
  false;

let gifStored =
  false;

let gifModeActive =
  false;

let gifUploading =
  false;


// ไฟล์ที่เลือกและผ่านการตรวจแล้ว
let selectedGifBytes =
  null;

let selectedGifUrl =
  null;


// ======================================================
// BATTERY
// ======================================================

const batteryCard =
  document.getElementById(
    "batteryCard"
  );


const batteryPercentElement =
  document.getElementById(
    "batteryPercent"
  );


const batteryVoltageElement =
  document.getElementById(
    "batteryVoltage"
  );


const batteryFill =
  document.getElementById(
    "batteryFill"
  );


const batteryNote =
  document.getElementById(
    "batteryNote"
  );


const batteryStatus =
  document.getElementById(
    "batteryStatus"
  );


const batteryStatusIcon =
  document.getElementById(
    "batteryStatusIcon"
  );


const batteryWarning =
  document.getElementById(
    "batteryWarning"
  );


const batteryWarningTitle =
  document.getElementById(
    "batteryWarningTitle"
  );


const batteryWarningText =
  document.getElementById(
    "batteryWarningText"
  );


// ======================================================
// DIAGNOSTICS
// ======================================================

const diagFirmware =
  document.getElementById(
    "diagFirmware"
  );


const diagBle =
  document.getElementById(
    "diagBle"
  );


const diagPowerSource =
  document.getElementById(
    "diagPowerSource"
  );


const diagSafety =
  document.getElementById(
    "diagSafety"
  );


const diagSense =
  document.getElementById(
    "diagSense"
  );


const runtimeElapsed =
  document.getElementById(
    "runtimeElapsed"
  );


const runtimeState =
  document.getElementById(
    "runtimeState"
  );


const runtimeStart =
  document.getElementById(
    "runtimeStart"
  );


const runtimeResetButton =
  document.getElementById(
    "runtimeResetButton"
  );


// ======================================================
// HELPERS
// ======================================================

function wait(ms) {

  return new Promise(
    resolve =>
      setTimeout(
        resolve,
        ms
      )
  );
}


// ------------------------------------------------------

function isConnected() {

  return Boolean(
    device &&
    device.gatt &&
    device.gatt.connected &&
    characteristic
  );
}


// ------------------------------------------------------

function updateCharacterCount() {

  characterCount.textContent =
    `${messageInput.value.length} / 100`;
}


// ======================================================
// BLE QUEUE
// ======================================================

function enqueueBleOperation(
  operation
) {

  const next =
    bleQueue.then(
      operation,
      operation
    );


  bleQueue =
    next.catch(
      () => {}
    );


  return next;
}


// ======================================================
// TIME FORMAT
// ======================================================

function formatRuntime(
  totalSeconds
) {

  const safe =
    Math.max(
      0,
      Math.floor(
        totalSeconds
      )
    );


  const hours =
    Math.floor(
      safe /
      3600
    );


  const minutes =
    Math.floor(
      (
        safe %
        3600
      )
      /
      60
    );


  const seconds =
    safe %
    60;


  return [
    hours,
    minutes,
    seconds
  ]
    .map(
      value =>
        String(
          value
        ).padStart(
          2,
          "0"
        )
    )
    .join(
      ":"
    );
}


// ======================================================
// RUNTIME CLOCK
// ======================================================

function renderRuntimeClock() {

  let seconds =
    runtimeServerSeconds;


  if (
    runtimeActiveUI
  ) {

    seconds +=
      Math.floor(
        (
          Date.now()
          -
          runtimeLastSyncTime
        )
        /
        1000
      );
  }


  runtimeElapsed.textContent =
    formatRuntime(
      seconds
    );
}


// ------------------------------------------------------

function updateRuntimeUI(
  active,
  seconds,
  startPercent,
  startMilliVolts,
  source
) {

  runtimeActiveUI =
    Boolean(
      active
    );


  runtimeServerSeconds =
    Number.isFinite(
      seconds
    )
      ? seconds
      : 0;


  runtimeLastSyncTime =
    Date.now();


  if (
    runtimeActiveUI
  ) {

    runtimeState.textContent =
      "Running";

  } else if (
    source === "USB"
  ) {

    runtimeState.textContent =
      "Paused";

  } else {

    runtimeState.textContent =
      "Waiting";
  }


  if (
    Number.isFinite(
      startPercent
    )
    &&
    startPercent >= 0
    &&
    Number.isFinite(
      startMilliVolts
    )
    &&
    startMilliVolts > 0
  ) {

    runtimeStart.textContent =
      `Started at ${startPercent}% • ${(
        startMilliVolts /
        1000
      ).toFixed(2)} V`;

  } else if (
    source === "USB"
  ) {

    runtimeStart.textContent =
      "Unplug USB to start a battery session";

  } else {

    runtimeStart.textContent =
      "Runtime baseline unavailable";
  }


  renderRuntimeClock();
}


// ------------------------------------------------------

function startRuntimeClock() {

  if (
    runtimeClockTimer
  ) {

    return;
  }


  runtimeClockTimer =
    setInterval(
      renderRuntimeClock,
      1000
    );
}


// ======================================================
// BATTERY UI RESET
// ======================================================

function resetBatteryClasses() {

  batteryFill.classList.remove(
    "low",
    "critical",
    "external"
  );


  batteryStatus.classList.remove(
    "normal",
    "low",
    "critical",
    "external"
  );


  batteryCard.classList.remove(
    "warning",
    "critical",
    "external"
  );


  batteryWarning.classList.remove(
    "critical"
  );
}


// ======================================================
// BATTERY WARNING
// ======================================================

function hideBatteryWarning() {

  batteryWarning.classList.add(
    "hidden"
  );
}


// ------------------------------------------------------

function showBatteryWarning(
  safety
) {

  batteryWarning.classList.remove(
    "hidden"
  );


  batteryWarning.classList.remove(
    "critical"
  );


  if (
    safety === "LOW"
  ) {

    batteryWarningTitle.textContent =
      "Low Battery";


    batteryWarningText.textContent =
      "Battery voltage is low. Charge the HairClip soon.";


    return;
  }


  if (
    safety === "CRITICAL"
  ) {

    batteryWarningTitle.textContent =
      "Critical Battery";


    batteryWarningText.textContent =
      "Battery voltage is critically low. Charge the HairClip now.";


    batteryWarning.classList.add(
      "critical"
    );
  }
}


// ======================================================
// POWER UI
// ======================================================

function updatePowerUI(
  source,
  percent,
  batteryMilliVolts,
  senseMilliVolts,
  safety
) {

  resetBatteryClasses();

  hideBatteryWarning();


  // ==================================================
  // USB
  // ==================================================

  if (
    source === "USB"
  ) {

    batteryPercentElement.textContent =
      "USB Power";


    batteryVoltageElement.textContent =
      "External";


    batteryFill.style.width =
      "100%";


    batteryFill.classList.add(
      "external"
    );


    batteryStatus.textContent =
      "External Power";


    batteryStatus.classList.add(
      "external"
    );


    batteryStatusIcon.textContent =
      "⚡";


    batteryCard.classList.add(
      "external"
    );


    batteryNote.textContent =
      "External power detected — battery percentage unavailable while USB is connected";


    return;
  }


  // ==================================================
  // BATTERY
  // ==================================================

  if (
    source === "BAT"
    &&
    Number.isFinite(
      percent
    )
    &&
    percent >= 0
  ) {

    const safePercent =
      Math.max(
        0,
        Math.min(
          100,
          percent
        )
      );


    batteryPercentElement.textContent =
      `${safePercent}%`;


    batteryFill.style.width =
      `${safePercent}%`;


    if (
      Number.isFinite(
        batteryMilliVolts
      )
      &&
      batteryMilliVolts > 0
    ) {

      batteryVoltageElement.textContent =
        `${(
          batteryMilliVolts /
          1000
        ).toFixed(2)} V`;

    } else {

      batteryVoltageElement.textContent =
        "--.-- V";
    }


    batteryNote.textContent =
      "Estimated from LiPo voltage";


    // ================================================
    // CRITICAL
    // ================================================

    if (
      safety === "CRITICAL"
    ) {

      batteryFill.classList.add(
        "critical"
      );


      batteryStatus.textContent =
        "Critical Battery";


      batteryStatus.classList.add(
        "critical"
      );


      batteryStatusIcon.textContent =
        "!!";


      batteryCard.classList.add(
        "critical"
      );


      showBatteryWarning(
        "CRITICAL"
      );


      return;
    }


    // ================================================
    // LOW
    // ================================================

    if (
      safety === "LOW"
    ) {

      batteryFill.classList.add(
        "low"
      );


      batteryStatus.textContent =
        "Low Battery";


      batteryStatus.classList.add(
        "low"
      );


      batteryStatusIcon.textContent =
        "!";


      batteryCard.classList.add(
        "warning"
      );


      showBatteryWarning(
        "LOW"
      );


      return;
    }


    // ================================================
    // NORMAL
    // ================================================

    batteryStatus.textContent =
      "Normal";


    batteryStatus.classList.add(
      "normal"
    );


    batteryStatusIcon.textContent =
      "●";


    return;
  }


  // ==================================================
  // UNKNOWN
  // ==================================================

  batteryPercentElement.textContent =
    "--%";


  batteryVoltageElement.textContent =
    Number.isFinite(
      senseMilliVolts
    )
    &&
    senseMilliVolts > 0

      ? `${(
          senseMilliVolts /
          1000
        ).toFixed(2)} V`

      : "--.-- V";


  batteryFill.style.width =
    "0%";


  batteryStatus.textContent =
    "Unknown";


  batteryStatusIcon.textContent =
    "?";


  batteryNote.textContent =
    "Waiting for HairClip";
}


// ======================================================
// DIAGNOSTICS UI
// ======================================================

function updateDiagnostics({
  firmwareVersion = "—",
  source = "UNK",
  safety = "NA",
  senseMilliVolts = null
} = {}) {

  diagFirmware.textContent =
    firmwareVersion
      ? `v${firmwareVersion}`
      : "—";


  diagBle.textContent =
    isConnected()
      ? "Connected"
      : "Disconnected";


  if (
    source === "BAT"
  ) {

    diagPowerSource.textContent =
      "Battery";

  } else if (
    source === "USB"
  ) {

    diagPowerSource.textContent =
      "USB / External";

  } else {

    diagPowerSource.textContent =
      "Unknown";
  }


  diagSafety.textContent =
    source === "BAT"
      ? safety
      : "N/A";


  if (
    Number.isFinite(
      senseMilliVolts
    )
    &&
    senseMilliVolts > 0
  ) {

    diagSense.textContent =
      `${(
        senseMilliVolts /
        1000
      ).toFixed(3)} V`;

  } else {

    diagSense.textContent =
      "—";
  }
}


// ======================================================
// CONTROLS
// ======================================================

function setControlsEnabled(
  enabled
) {

  messageInput.disabled =
    !enabled;


  sendButton.disabled =
    !enabled;


  scrollToggle.disabled =
    !enabled;


  displayToggle.disabled =
    !enabled;


  runtimeResetButton.disabled =
    !enabled;


  iconButtons.forEach(
    button => {

      button.disabled =
        !enabled;
    }
  );


  setBackgroundControlsEnabled(
    enabled
    &&
    backgroundSupported
  );


  setGifControlsEnabled(
    enabled
    &&
    gifSupported
  );
}


function setGifControlsEnabled(
  enabled
) {

  const ready =
    enabled
    &&
    !gifUploading;


  gifFileInput.disabled =
    !ready;


  gifUploadButton.disabled =
    !ready
    ||
    !selectedGifBytes;


  modeTextButton.disabled =
    !ready;


  modeGifButton.disabled =
    !ready
    ||
    !gifStored;


  gifDeleteButton.disabled =
    !ready
    ||
    !gifStored;
}


function updateGifUI() {

  modeTextButton.classList.toggle(
    "active",
    gifSupported
    &&
    !gifModeActive
  );


  modeGifButton.classList.toggle(
    "active",
    gifSupported
    &&
    gifModeActive
  );


  if (
    !isConnected()
  ) {

    gifStatus.textContent =
      "—";

  } else if (
    !gifSupported
  ) {

    gifStatus.textContent =
      "Update firmware";

  } else if (
    gifModeActive
  ) {

    gifStatus.textContent =
      "Playing GIF";

  } else {

    gifStatus.textContent =
      gifStored
        ? "Showing text"
        : "No GIF stored";
  }
}


function gifErrorMessage(
  code
) {

  switch (
    code
  ) {

    case "SIZE":
      return "File too large (max 32 KB)";

    case "MEM":
      return "HairClip is low on memory";

    case "FORMAT":
      return "Not a GIF, or larger than 240×135";

    case "DECODE":
      return "HairClip could not read this GIF";

    case "WRITE":
      return "Playing, but could not save to flash";

    default:
      return "Transfer error — please try again";
  }
}


// ตรวจ GIF จาก header ก่อนส่ง
function inspectGif(
  bytes
) {

  if (
    bytes.length < 13
  ) {

    return {
      error:
        "File is too small to be a GIF"
    };
  }


  const signature =
    String.fromCharCode(
      ...bytes.subarray(
        0,
        6
      )
    );


  if (
    signature !== "GIF87a"
    &&
    signature !== "GIF89a"
  ) {

    return {
      error:
        "Not a GIF file"
    };
  }


  const width =
    bytes[6]
    |
    (bytes[7] << 8);


  const height =
    bytes[8]
    |
    (bytes[9] << 8);


  if (
    width > GIF_MAX_WIDTH
    ||
    height > GIF_MAX_HEIGHT
  ) {

    return {
      width,
      height,
      error:
        `${width}×${height} is too big (max ${GIF_MAX_WIDTH}×${GIF_MAX_HEIGHT})`
    };
  }


  if (
    bytes.length > GIF_MAX_BYTES
  ) {

    return {
      width,
      height,
      error:
        `${formatBytes(bytes.length)} is too large (max 32 KB)`
    };
  }


  const scale =
    Math.max(
      1,
      Math.min(
        Math.floor(
          GIF_MAX_WIDTH / width
        ),
        Math.floor(
          GIF_MAX_HEIGHT / height
        )
      )
    );


  return {
    width,
    height,
    scale,
    error:
      null
  };
}


function formatBytes(
  bytes
) {

  return bytes < 1024
    ? `${bytes} B`
    : `${(bytes / 1024).toFixed(1)} KB`;
}


function setGifProgress(
  fraction
) {

  gifProgressFill.style.width =
    `${Math.round(
      Math.min(
        1,
        Math.max(
          0,
          fraction
        )
      )
      *
      100
    )}%`;
}

function setBackgroundControlsEnabled(
  enabled
) {

  backgroundSwatches.forEach(
    button => {

      button.disabled =
        !enabled;
    }
  );


  backgroundColorInput.disabled =
    !enabled;
}


function normalizeHexColor(
  value
) {

  const hex =
    String(
      value || ""
    )
      .trim()
      .replace(
        /^#/,
        ""
      )
      .toUpperCase();


  return /^[0-9A-F]{6}$/.test(
    hex
  )
    ? hex
    : null;
}


function updateBackgroundUI(
  hex
) {

  if (
    !hex
  ) {

    backgroundValue.textContent =
      isConnected()
      &&
      !backgroundSupported
        ? "Update firmware"
        : "—";


    backgroundSwatches.forEach(
      button => {

        button.classList.remove(
          "selected"
        );
      }
    );


    return;
  }


  backgroundValue.textContent =
    `#${hex}`;


  gifPreviewBox.style.setProperty(
    "--preview-bg",
    `#${hex}`
  );


  backgroundColorInput.value =
    `#${hex.toLowerCase()}`;


  backgroundSwatches.forEach(
    button => {

      button.classList.toggle(
        "selected",
        button.dataset.color === hex
      );
    }
  );
}


// ======================================================
// CONNECTION UI
// ======================================================

function setConnectionStatus(
  connected
) {

  if (
    connected
  ) {

    statusText.textContent =
      "Connected";


    statusBadge.classList.remove(
      "disconnected"
    );


    statusBadge.classList.add(
      "connected"
    );


    connectButton.textContent =
      "Disconnect";


    diagBle.textContent =
      "Connected";


    setControlsEnabled(
      true
    );


    return;
  }


  statusText.textContent =
    "Disconnected";


  statusBadge.classList.remove(
    "connected"
  );


  statusBadge.classList.add(
    "disconnected"
  );


  connectButton.textContent =
    device
      ? "Reconnect HairClip"
      : "Connect HairClip";


  diagBle.textContent =
    "Disconnected";


  // ต้องอ่าน state ใหม่ทุกครั้งที่ต่อ
  // เผื่อเครื่องถัดไปเป็น firmware เก่า
  backgroundSupported =
    false;


  updateBackgroundUI(
    null
  );


  gifSupported =
    false;

  gifStored =
    false;

  gifModeActive =
    false;


  updateGifUI();


  setControlsEnabled(
    false
  );


  updatePowerUI(
    "UNK",
    null,
    null,
    null,
    "NA"
  );
}


// ======================================================
// CLEAR CONNECTION
// ======================================================

function clearConnection() {

  characteristic =
    null;

  gifCharacteristic =
    null;


  stopAutoRefresh();


  setConnectionStatus(
    false
  );
}


// ======================================================
// READ STATE
// ======================================================

async function readControllerStateDirect({
  updateMessage = true,
  silent = false
} = {}) {

  if (
    !characteristic
  ) {

    return null;
  }


  try {

    const value =
      await characteristic.readValue();


    const response =
      new TextDecoder().decode(
        value
      );


    const newlineIndex =
      response.indexOf(
        "\n"
      );


    if (
      newlineIndex === -1
    ) {

      throw new Error(
        "Invalid HairClip response"
      );
    }


    const stateLine =
      response
        .slice(
          0,
          newlineIndex
        )
        .trim();


    const currentMessage =
      response
        .slice(
          newlineIndex + 1
        )
        .trim();


    const parts =
      stateLine.split(
        ","
      );


    if (
      parts.length < 2
    ) {

      throw new Error(
        "Invalid state response"
      );
    }


    const scrollEnabled =
      parts[0] === "1";


    const displayEnabled =
      parts[1] === "1";


    let source =
      "UNK";


    let batteryPercent =
      null;


    let batteryMilliVolts =
      null;


    let senseMilliVolts =
      null;


    let runtimeActive =
      false;


    let runtimeSeconds =
      0;


    let runtimeStartPercent =
      -1;


    let runtimeStartMilliVolts =
      0;


    let safety =
      "NA";


    let firmwareVersion =
      "Legacy";


    const backgroundHex =
      normalizeHexColor(
        parts[12]
      );


    const hasGifFields =
      parts.length >= 15;


    const displayModeGif =
      hasGifFields
      &&
      parts[13] === "G";


    const gifOnDevice =
      hasGifFields
      &&
      parts[14] === "1";


    // ==================================================
    // V2.12
    // ==================================================

    if (
      parts.length >= 12
    ) {

      source =
        parts[2];


      batteryPercent =
        Number(
          parts[3]
        );


      batteryMilliVolts =
        Number(
          parts[4]
        );


      senseMilliVolts =
        Number(
          parts[5]
        );


      runtimeActive =
        parts[6] === "1";


      runtimeSeconds =
        Number(
          parts[7]
        );


      runtimeStartPercent =
        Number(
          parts[8]
        );


      runtimeStartMilliVolts =
        Number(
          parts[9]
        );


      safety =
        parts[10];


      firmwareVersion =
        parts[11];
    }


    // ==================================================
    // V2.9 / V2.10 compatibility
    // ==================================================

    else if (
      parts.length >= 10
    ) {

      source =
        parts[2];


      batteryPercent =
        Number(
          parts[3]
        );


      batteryMilliVolts =
        Number(
          parts[4]
        );


      senseMilliVolts =
        Number(
          parts[5]
        );


      runtimeActive =
        parts[6] === "1";


      runtimeSeconds =
        Number(
          parts[7]
        );


      runtimeStartPercent =
        Number(
          parts[8]
        );


      runtimeStartMilliVolts =
        Number(
          parts[9]
        );


      safety =
        "NA";
    }


    // ==================================================
    // V2.8.2 compatibility
    // ==================================================

    else if (
      parts.length >= 6
    ) {

      source =
        parts[2];


      batteryPercent =
        Number(
          parts[3]
        );


      batteryMilliVolts =
        Number(
          parts[4]
        );


      senseMilliVolts =
        Number(
          parts[5]
        );
    }


    scrollToggle.checked =
      scrollEnabled;


    displayToggle.checked =
      displayEnabled;


    backgroundSupported =
      backgroundHex !== null;


    updateBackgroundUI(
      backgroundHex
    );


    if (
      isConnected()
    ) {

      setBackgroundControlsEnabled(
        backgroundSupported
      );
    }


    gifSupported =
      hasGifFields
      &&
      Boolean(
        gifCharacteristic
      );


    gifStored =
      gifOnDevice;


    gifModeActive =
      displayModeGif;


    updateGifUI();


    if (
      isConnected()
    ) {

      setGifControlsEnabled(
        gifSupported
      );
    }


    updatePowerUI(
      source,
      batteryPercent,
      batteryMilliVolts,
      senseMilliVolts,
      safety
    );


    updateRuntimeUI(
      runtimeActive,
      runtimeSeconds,
      runtimeStartPercent,
      runtimeStartMilliVolts,
      source
    );


    updateDiagnostics({
      firmwareVersion,
      source,
      safety,
      senseMilliVolts
    });


    if (
      updateMessage
    ) {

      messageInput.value =
        currentMessage;


      updateCharacterCount();
    }


    return {

      scrollEnabled,

      displayEnabled,

      source,

      batteryPercent,

      batteryMilliVolts,

      senseMilliVolts,

      runtimeActive,

      runtimeSeconds,

      runtimeStartPercent,

      runtimeStartMilliVolts,

      safety,

      firmwareVersion,

      backgroundHex,

      displayModeGif,

      gifStored:
        gifOnDevice,

      message:
        currentMessage
    };


  } catch (error) {

    console.error(
      "State sync failed:",
      error
    );


    if (
      !device
      ||
      !device.gatt
      ||
      !device.gatt.connected
    ) {

      clearConnection();


      log.textContent =
        "Connection lost";

    } else if (
      !silent
    ) {

      log.textContent =
        `State sync failed: ${error.message}`;
    }


    return null;
  }
}


// ======================================================
// QUEUED READ
// ======================================================

function syncControllerState(
  options = {}
) {

  return enqueueBleOperation(
    () =>
      readControllerStateDirect(
        options
      )
  );
}


// ======================================================
// AUTO REFRESH
// ======================================================

function startAutoRefresh() {

  stopAutoRefresh();


  autoRefreshTimer =
    setInterval(

      async () => {

        if (
          !isConnected()
        ) {

          return;
        }


        await syncControllerState({

          updateMessage:
            false,

          silent:
            true
        });
      },

      AUTO_REFRESH_INTERVAL
    );
}


// ------------------------------------------------------

function stopAutoRefresh() {

  if (
    autoRefreshTimer
  ) {

    clearInterval(
      autoRefreshTimer
    );


    autoRefreshTimer =
      null;
  }
}


// ======================================================
// CONNECT DEVICE
// ======================================================

async function connectToDevice() {

  if (
    !device
  ) {

    throw new Error(
      "No Bluetooth device selected"
    );
  }


  log.textContent =
    `Connecting to ${
      device.name ||
      "HairClip"
    }...`;


  let server;


  if (
    device.gatt.connected
  ) {

    server =
      device.gatt;

  } else {

    server =
      await device.gatt.connect();
  }


  const service =
    await server.getPrimaryService(
      SERVICE_UUID
    );


  characteristic =
    await service.getCharacteristic(
      CHARACTERISTIC_UUID
    );


  // Firmware เก่าไม่มี characteristic นี้
  try {

    gifCharacteristic =
      await service.getCharacteristic(
        GIF_DATA_UUID
      );

  } catch {

    gifCharacteristic =
      null;
  }


  setConnectionStatus(
    true
  );


  log.textContent =
    "Synchronizing state...";


  const state =
    await syncControllerState({
      updateMessage: true
    });


  if (
    !state
  ) {

    throw new Error(
      "State synchronization failed"
    );
  }


  startAutoRefresh();


  log.textContent =
    `Connected to ${
      device.name ||
      "HairClip"
    }`;
}


// ======================================================
// SELECT DEVICE
// ======================================================

async function selectHairClip() {

  log.textContent =
    "Searching for HairClip...";


  const selectedDevice =
    await navigator.bluetooth.requestDevice({

      filters: [
        {
          name:
            "HairClip-V1"
        }
      ],

      optionalServices: [
        SERVICE_UUID
      ]
    });


  device =
    selectedDevice;


  device.addEventListener(
    "gattserverdisconnected",
    handleDisconnected
  );
}


// ======================================================
// CONNECT
// ======================================================

async function connectHairClip() {

  if (
    isConnecting
  ) {

    return;
  }


  if (
    !navigator.bluetooth
  ) {

    log.textContent =
      "Web Bluetooth is not supported in this browser";


    return;
  }


  isConnecting =
    true;


  connectButton.disabled =
    true;


  manualDisconnect =
    false;


  try {

    if (
      !device
    ) {

      await selectHairClip();
    }


    await connectToDevice();


  } catch (error) {

    console.error(
      "Connection failed:",
      error
    );


    characteristic =
      null;


    stopAutoRefresh();


    setConnectionStatus(
      false
    );


    if (
      error.name ===
      "NotFoundError"
    ) {

      log.textContent =
        "Bluetooth selection cancelled";

    } else {

      log.textContent =
        `Connection failed: ${error.message}`;
    }


  } finally {

    isConnecting =
      false;


    connectButton.disabled =
      false;
  }
}


// ======================================================
// DISCONNECT
// ======================================================

function disconnectHairClip() {

  manualDisconnect =
    true;


  stopAutoRefresh();


  if (
    device
    &&
    device.gatt
    &&
    device.gatt.connected
  ) {

    device.gatt.disconnect();

  } else {

    clearConnection();


    log.textContent =
      "HairClip disconnected";
  }
}


// ======================================================
// DISCONNECT EVENT
// ======================================================

function handleDisconnected() {

  characteristic =
    null;

  gifCharacteristic =
    null;


  stopAutoRefresh();


  setConnectionStatus(
    false
  );


  log.textContent =
    manualDisconnect
      ? "HairClip disconnected"
      : "Connection lost — tap Reconnect HairClip";


  manualDisconnect =
    false;
}


// ======================================================
// WRITE
// ======================================================

async function sendCommandDirect(
  command
) {

  if (
    !isConnected()
  ) {

    clearConnection();


    log.textContent =
      "HairClip is not connected";


    return false;
  }


  try {

    const encoder =
      new TextEncoder();


    await characteristic.writeValue(
      encoder.encode(
        command
      )
    );


    return true;


  } catch (error) {

    console.error(
      "BLE write failed:",
      error
    );


    if (
      !device?.gatt?.connected
    ) {

      clearConnection();
    }


    log.textContent =
      `BLE error: ${error.message}`;


    return false;
  }
}


// ======================================================
// SEND + SYNC
// ======================================================

function sendAndSync(
  command,
  {
    updateMessage = false
  } = {}
) {

  return enqueueBleOperation(

    async () => {

      const success =
        await sendCommandDirect(
          command
        );


      if (
        !success
      ) {

        return null;
      }


      await wait(
        100
      );


      return await readControllerStateDirect({

        updateMessage,

        silent:
          false
      });
    }
  );
}


// ======================================================
// ICON INSERTION
// ======================================================

function insertIconToken(
  token
) {

  if (
    messageInput.disabled
  ) {

    return;
  }


  const value =
    messageInput.value;


  const start =
    messageInput.selectionStart
    ??
    value.length;


  const end =
    messageInput.selectionEnd
    ??
    value.length;


  const before =
    value.slice(
      0,
      start
    );


  const after =
    value.slice(
      end
    );


  let inserted =
    token;


  if (
    before.length > 0
    &&
    !before.endsWith(
      " "
    )
  ) {

    inserted =
      " "
      +
      inserted;
  }


  if (
    after.length > 0
    &&
    !after.startsWith(
      " "
    )
  ) {

    inserted +=
      " ";
  }


  const result =
    before
    +
    inserted
    +
    after;


  if (
    result.length >
    100
  ) {

    log.textContent =
      "Message limit reached";


    return;
  }


  messageInput.value =
    result;


  updateCharacterCount();


  const cursor =
    before.length
    +
    inserted.length;


  messageInput.focus();


  messageInput.setSelectionRange(
    cursor,
    cursor
  );
}


// ------------------------------------------------------

iconButtons.forEach(
  button => {

    button.addEventListener(
      "click",
      () => {

        insertIconToken(
          button.dataset.token
        );
      }
    );
  }
);


// ======================================================
// CONNECT BUTTON
// ======================================================

connectButton.addEventListener(

  "click",

  async () => {

    if (
      device?.gatt?.connected
    ) {

      disconnectHairClip();

    } else {

      await connectHairClip();
    }
  }
);


// ======================================================
// INPUT
// ======================================================

messageInput.addEventListener(
  "input",
  updateCharacterCount
);


// ======================================================
// SEND MESSAGE
// ======================================================

sendButton.addEventListener(

  "click",

  async () => {

    const text =
      messageInput
        .value
        .trim();


    if (
      !text
    ) {

      log.textContent =
        "Type a message first";


      return;
    }


    sendButton.disabled =
      true;


    sendButton.textContent =
      "Sending...";


    const state =
      await sendAndSync(

        `TEXT:${text}`,

        {
          updateMessage:
            true
        }
      );


    if (
      state
    ) {

      sendButton.textContent =
        "Sent ✓";


      log.textContent =
        "Message updated";
    }


    setTimeout(

      () => {

        sendButton.textContent =
          "Send Message";


        if (
          isConnected()
        ) {

          sendButton.disabled =
            false;
        }
      },

      800
    );
  }
);


// ======================================================
// ENTER
// ======================================================

messageInput.addEventListener(

  "keydown",

  event => {

    if (
      event.key ===
      "Enter"
    ) {

      event.preventDefault();


      if (
        !sendButton.disabled
      ) {

        sendButton.click();
      }
    }
  }
);


// ======================================================
// SCROLL
// ======================================================

scrollToggle.addEventListener(

  "change",

  async () => {

    const requested =
      scrollToggle.checked;


    scrollToggle.disabled =
      true;


    const state =
      await sendAndSync(

        requested
          ? "SCROLL:ON"
          : "SCROLL:OFF",

        {
          updateMessage:
            false
        }
      );


    if (
      state
    ) {

      if (
        !requested
        &&
        state.scrollEnabled
      ) {

        log.textContent =
          "Message is too long — scrolling stays ON";

      } else {

        log.textContent =
          state.scrollEnabled
            ? "Scrolling ON"
            : "Scrolling OFF";
      }
    }


    if (
      isConnected()
    ) {

      scrollToggle.disabled =
        false;
    }
  }
);


// ======================================================
// DISPLAY
// ======================================================

displayToggle.addEventListener(

  "change",

  async () => {

    displayToggle.disabled =
      true;


    const state =
      await sendAndSync(

        displayToggle.checked
          ? "DISPLAY:ON"
          : "DISPLAY:OFF",

        {
          updateMessage:
            false
        }
      );


    if (
      state
    ) {

      log.textContent =
        state.displayEnabled
          ? "Display ON"
          : "Display OFF";
    }


    if (
      isConnected()
    ) {

      displayToggle.disabled =
        false;
    }
  }
);


// ======================================================
// BACKGROUND
// ======================================================

async function setBackground(
  hex
) {

  const color =
    normalizeHexColor(
      hex
    );


  if (
    !color
    ||
    !backgroundSupported
  ) {

    return;
  }


  setBackgroundControlsEnabled(
    false
  );


  log.textContent =
    `Changing background to #${color}...`;


  const state =
    await sendAndSync(

      `BG:${color}`,

      {
        updateMessage:
          false
      }
    );


  if (
    state
  ) {

    log.textContent =
      state.backgroundHex === color
        ? `Background #${color}`
        : "Background change failed";
  }


  if (
    isConnected()
  ) {

    setBackgroundControlsEnabled(
      backgroundSupported
    );
  }
}


backgroundSwatches.forEach(
  button => {

    button.addEventListener(

      "click",

      () => {

        setBackground(
          button.dataset.color
        );
      }
    );
  }
);


// "change" ยิงตอนปิดตัวเลือกสี
// ไม่ใช้ "input" เพื่อไม่ให้ส่ง BLE รัว ๆ
backgroundColorInput.addEventListener(

  "change",

  () => {

    setBackground(
      backgroundColorInput.value
    );
  }
);


// ======================================================
// PIXEL GIF
// ======================================================

gifFileInput.addEventListener(

  "change",

  async () => {

    const file =
      gifFileInput.files?.[0];


    selectedGifBytes =
      null;


    if (
      selectedGifUrl
    ) {

      URL.revokeObjectURL(
        selectedGifUrl
      );


      selectedGifUrl =
        null;
    }


    gifPreview.classList.add(
      "hidden"
    );

    gifPreviewHint.classList.remove(
      "hidden"
    );

    gifInfo.classList.remove(
      "error"
    );


    if (
      !file
    ) {

      setGifControlsEnabled(
        isConnected()
        &&
        gifSupported
      );

      return;
    }


    const bytes =
      new Uint8Array(
        await file.arrayBuffer()
      );


    const info =
      inspectGif(
        bytes
      );


    if (
      info.error
    ) {

      gifInfo.textContent =
        info.error;


      gifInfo.classList.add(
        "error"
      );

    } else {

      selectedGifBytes =
        bytes;


      selectedGifUrl =
        URL.createObjectURL(
          file
        );


      gifPreview.src =
        selectedGifUrl;


      // แสดงขนาดจริงบนจอ 240×135
      gifPreview.style.width =
        `${(info.width * info.scale / GIF_MAX_WIDTH) * 100}%`;


      gifPreview.classList.remove(
        "hidden"
      );

      gifPreviewHint.classList.add(
        "hidden"
      );


      gifInfo.textContent =
        `${info.width}×${info.height} · ${formatBytes(bytes.length)} · shown ×${info.scale}`;
    }


    setGifControlsEnabled(
      isConnected()
      &&
      gifSupported
    );
  }
);


async function uploadGif(
  bytes
) {

  return enqueueBleOperation(

    async () => {

      const writePacket =
        packet =>
          gifCharacteristic.writeValueWithResponse
            ? gifCharacteristic.writeValueWithResponse(
                packet
              )
            : gifCharacteristic.writeValue(
                packet
              );


      const readStatus =
        async () => {

          const value =
            await gifCharacteristic.readValue();


          const [
            state,
            received,
            size,
            error
          ] =
            new TextDecoder()
              .decode(
                value
              )
              .split(
                ","
              );


          return {
            state,
            received:
              Number(
                received
              ),
            size:
              Number(
                size
              ),
            error:
              (error || "").trim()
          };
        };


      const startTime =
        performance.now();


      try {

        // BEGIN
        const begin =
          new Uint8Array(
            5
          );


        begin[0] =
          0x01;


        new DataView(
          begin.buffer
        ).setUint32(
          1,
          bytes.length,
          true
        );


        await writePacket(
          begin
        );


        let status =
          await readStatus();


        if (
          status.state !== "RX"
        ) {

          throw new Error(
            gifErrorMessage(
              status.error
            )
          );
        }


        // DATA
        for (
          let offset = 0;
          offset < bytes.length;
          offset += GIF_CHUNK_SIZE
        ) {

          if (
            !isConnected()
          ) {

            throw new Error(
              "HairClip disconnected"
            );
          }


          const chunk =
            bytes.subarray(
              offset,
              offset + GIF_CHUNK_SIZE
            );


          const packet =
            new Uint8Array(
              5 + chunk.length
            );


          packet[0] =
            0x02;


          new DataView(
            packet.buffer
          ).setUint32(
            1,
            offset,
            true
          );


          packet.set(
            chunk,
            5
          );


          await writePacket(
            packet
          );


          setGifProgress(
            (offset + chunk.length)
            /
            bytes.length
          );
        }


        // END
        await writePacket(
          Uint8Array.of(
            0x03
          )
        );


        // รอ HairClip บันทึกไฟล์
        for (
          let attempt = 0;
          attempt < 40;
          attempt++
        ) {

          status =
            await readStatus();


          if (
            status.state === "OK"
            ||
            status.state === "ERR"
          ) {

            break;
          }


          await wait(
            100
          );
        }


        if (
          status.state === "ERR"
          &&
          status.error !== "WRITE"
        ) {

          throw new Error(
            gifErrorMessage(
              status.error
            )
          );
        }


        if (
          status.state !== "OK"
          &&
          status.state !== "ERR"
        ) {

          throw new Error(
            "HairClip did not confirm the upload"
          );
        }


        const seconds =
          (performance.now() - startTime)
          /
          1000;


        const state =
          await readControllerStateDirect({
            updateMessage:
              false,
            silent:
              true
          });


        return {
          state,
          seconds,
          warning:
            status.state === "ERR"
              ? gifErrorMessage(
                  status.error
                )
              : null
        };

      } catch (error) {

        // บอก HairClip ให้ทิ้งข้อมูลที่ค้าง
        if (
          isConnected()
        ) {

          try {

            await writePacket(
              Uint8Array.of(
                0x04
              )
            );

          } catch {}
        }


        throw error;
      }
    }
  );
}


gifUploadButton.addEventListener(

  "click",

  async () => {

    if (
      !selectedGifBytes
      ||
      !gifCharacteristic
    ) {

      return;
    }


    const bytes =
      selectedGifBytes;


    gifUploading =
      true;


    setGifControlsEnabled(
      false
    );


    setGifProgress(
      0
    );


    gifProgress.classList.remove(
      "hidden"
    );


    log.textContent =
      `Uploading GIF (${formatBytes(bytes.length)})...`;


    try {

      const result =
        await uploadGif(
          bytes
        );


      const speed =
        bytes.length
        /
        1024
        /
        Math.max(
          result.seconds,
          0.1
        );


      log.textContent =
        result.warning
          ? result.warning
          : `GIF uploaded in ${result.seconds.toFixed(1)} s (${speed.toFixed(1)} KB/s)`;

    } catch (error) {

      console.error(
        "GIF upload failed:",
        error
      );


      log.textContent =
        `GIF upload failed: ${error.message}`;

    } finally {

      gifUploading =
        false;


      gifProgress.classList.add(
        "hidden"
      );


      setGifControlsEnabled(
        isConnected()
        &&
        gifSupported
      );
    }
  }
);


async function setDisplayModeRequest(
  gif
) {

  setGifControlsEnabled(
    false
  );


  const state =
    await sendAndSync(

      gif
        ? "MODE:GIF"
        : "MODE:TEXT",

      {
        updateMessage:
          false
      }
    );


  if (
    state
  ) {

    log.textContent =
      state.displayModeGif
        ? "Showing GIF"
        : "Showing text";
  }


  setGifControlsEnabled(
    isConnected()
    &&
    gifSupported
  );
}


modeTextButton.addEventListener(
  "click",
  () => setDisplayModeRequest(
    false
  )
);


modeGifButton.addEventListener(
  "click",
  () => setDisplayModeRequest(
    true
  )
);


gifDeleteButton.addEventListener(

  "click",

  async () => {

    if (
      !confirm(
        "Delete the GIF stored on HairClip?"
      )
    ) {

      return;
    }


    setGifControlsEnabled(
      false
    );


    const state =
      await sendAndSync(

        "GIF:DELETE",

        {
          updateMessage:
            false
        }
      );


    if (
      state
    ) {

      log.textContent =
        "GIF deleted";
    }


    setGifControlsEnabled(
      isConnected()
      &&
      gifSupported
    );
  }
);


// ======================================================
// RESET RUNTIME
// ======================================================

runtimeResetButton.addEventListener(

  "click",

  async () => {

    runtimeResetButton.disabled =
      true;


    log.textContent =
      "Resetting runtime test...";


    const state =
      await sendAndSync(

        "RUNTIME:RESET",

        {
          updateMessage:
            false
        }
      );


    if (
      state
    ) {

      log.textContent =
        state.source === "BAT"
          ? "Runtime test restarted"
          : "Runtime reset — unplug USB to start";
    }


    if (
      isConnected()
    ) {

      runtimeResetButton.disabled =
        false;
    }
  }
);


// ======================================================
// INITIAL
// ======================================================

startRuntimeClock();


updatePowerUI(
  "UNK",
  null,
  null,
  null,
  "NA"
);


updateRuntimeUI(
  false,
  0,
  -1,
  0,
  "UNK"
);


updateDiagnostics({
  firmwareVersion:
    "",
  source:
    "UNK",
  safety:
    "NA",
  senseMilliVolts:
    null
});


setConnectionStatus(
  false
);
"""Add the Flip Board control to a WebUI3 index.html.gz release asset."""

import gzip
import re
import sys
from pathlib import Path


DEFAULT_WEBUI = (
    Path(__file__).resolve().parents[1]
    / "FluidNC"
    / "data"
    / "index-webui-3.html.gz"
)
MARKER_START = "<!-- fluidnc-flip-board-start -->"
MARKER_END = "<!-- fluidnc-flip-board-end -->"

CUSTOMIZATION = r'''<!-- fluidnc-flip-board-start -->
<style id="fluidnc-a-axis-style">
  #fluidnc-machine-panel .fluidnc-machine-panel-body {
    padding: 0.35rem;
    overflow-y: auto;
  }
  #fluidnc-machine-panel .fluidnc-machine-panel-title {
    font-weight: 700;
  }
  #fluidnc-custom-controls {
    margin: 0.35rem 0;
    padding: 0.45rem;
    border: 1px solid rgba(87, 85, 217, 0.28);
    border-radius: 0.4rem;
    background: rgba(87, 85, 217, 0.06);
  }
  #fluidnc-custom-controls .fluidnc-a-header,
  #fluidnc-custom-controls .fluidnc-a-monitor,
  #fluidnc-custom-controls .fluidnc-a-actions,
  #fluidnc-custom-controls .fluidnc-a-target-row,
  #fluidnc-custom-controls .fluidnc-a-io-row {
    display: flex;
    align-items: center;
    gap: 0.3rem;
  }
  #fluidnc-custom-controls .fluidnc-a-header {
    justify-content: space-between;
    margin-bottom: 0.3rem;
  }
  #fluidnc-custom-controls .fluidnc-a-title {
    font-size: 0.78rem;
    font-weight: 700;
  }
  #fluidnc-custom-controls .fluidnc-a-monitor {
    justify-content: center;
    min-height: 2.2rem;
    margin-bottom: 0.3rem;
    border-radius: 0.3rem;
    background: rgba(255, 255, 255, 0.72);
  }
  #fluidnc-a-axis-position {
    font-size: 1.25rem;
    font-variant-numeric: tabular-nums;
    font-weight: 700;
    line-height: 1;
  }
  #fluidnc-custom-controls .fluidnc-a-unit {
    align-self: flex-end;
    margin-bottom: 0.2rem;
    font-size: 0.7rem;
    color: #66758c;
  }
  #fluidnc-custom-controls .fluidnc-a-actions {
    display: grid;
    grid-template-columns: repeat(3, minmax(0, 1fr));
    margin-bottom: 0.3rem;
  }
  #fluidnc-custom-controls .fluidnc-a-actions .btn {
    width: 100%;
    height: 1.7rem;
    padding: 0.15rem 0.25rem;
    font-size: 0.7rem;
  }
  #fluidnc-custom-controls .fluidnc-a-target-row input {
    min-width: 0;
    flex: 1 1 auto;
  }
  #fluidnc-custom-controls .fluidnc-a-target-row .btn {
    flex: 0 0 auto;
    height: 1.7rem;
    padding: 0.15rem 0.45rem;
    font-size: 0.7rem;
  }
  #fluidnc-custom-controls .fluidnc-a-target-row input {
    height: 1.7rem;
    font-size: 0.72rem;
  }
  #fluidnc-a-axis-message {
    min-height: 0.9rem;
    margin-top: 0.2rem;
    font-size: 0.65rem;
    color: #66758c;
  }
  #fluidnc-a-axis-message[data-error="true"] {
    color: #e85600;
  }
  #fluidnc-custom-controls .fluidnc-a-io-row {
    flex-wrap: wrap;
    margin-top: 0.2rem;
    padding-top: 0.25rem;
    border-top: 1px solid rgba(87, 85, 217, 0.18);
  }
  #fluidnc-custom-controls .fluidnc-io-switch {
    margin: 0 0.45rem 0 0;
    font-size: 0.7rem;
  }
  #fluidnc-atc-controls {
    margin: 0.35rem 0;
    padding: 0.55rem;
    border: 1px solid rgba(230, 133, 28, 0.35);
    border-radius: 0.4rem;
    background: rgba(230, 133, 28, 0.07);
  }
  #fluidnc-atc-controls .fluidnc-atc-header,
  #fluidnc-atc-controls .fluidnc-atc-current,
  #fluidnc-atc-controls .fluidnc-atc-set-current,
  #fluidnc-atc-controls .fluidnc-atc-pushrod-settings {
    display: flex;
    align-items: center;
    gap: 0.35rem;
  }
  #fluidnc-atc-controls .fluidnc-atc-header {
    justify-content: space-between;
    margin-bottom: 0.45rem;
  }
  #fluidnc-atc-controls .fluidnc-atc-title {
    font-size: 0.82rem;
    font-weight: 700;
  }
  #fluidnc-atc-controls .fluidnc-atc-current {
    justify-content: center;
    margin-bottom: 0.45rem;
    padding: 0.35rem;
    border-radius: 0.3rem;
    background: rgba(255, 255, 255, 0.72);
  }
  #fluidnc-atc-tool-number {
    min-width: 2rem;
    font-size: 1.2rem;
    font-weight: 700;
    text-align: center;
  }
  #fluidnc-atc-controls .fluidnc-atc-tool-grid {
    display: grid;
    grid-template-columns: repeat(3, minmax(0, 1fr));
    gap: 0.3rem;
    margin-bottom: 0.45rem;
  }
  #fluidnc-atc-controls .fluidnc-atc-tool-grid .btn,
  #fluidnc-atc-controls .fluidnc-atc-pushrod-actions .btn {
    width: 100%;
    min-height: 1.8rem;
    padding: 0.15rem 0.3rem;
    font-size: 0.7rem;
  }
  #fluidnc-atc-controls .fluidnc-atc-set-current,
  #fluidnc-atc-controls .fluidnc-atc-pushrod-settings {
    margin-bottom: 0.4rem;
  }
  #fluidnc-atc-controls select,
  #fluidnc-atc-controls input {
    min-width: 0;
    height: 1.8rem;
    font-size: 0.72rem;
  }
  #fluidnc-atc-controls .fluidnc-atc-set-current select,
  #fluidnc-atc-controls .fluidnc-atc-pushrod-settings input {
    flex: 1 1 auto;
  }
  #fluidnc-atc-controls .fluidnc-atc-pushrod-actions {
    display: grid;
    grid-template-columns: repeat(3, minmax(0, 1fr));
    gap: 0.3rem;
  }
  #fluidnc-atc-message {
    min-height: 1rem;
    margin-top: 0.35rem;
    font-size: 0.68rem;
    color: #66758c;
  }
  #fluidnc-atc-message[data-error="true"] {
    color: #e85600;
  }
  #fluidnc-atc-controls .fluidnc-atc-warning {
    margin-bottom: 0.4rem;
    font-size: 0.66rem;
    line-height: 1.35;
    color: #9b5b14;
  }
  @media (max-width: 560px) {
    #fluidnc-custom-controls {
      padding: 0.4rem;
    }
    #fluidnc-custom-controls .fluidnc-a-target-row {
      align-items: stretch;
    }
    #fluidnc-atc-controls .fluidnc-atc-tool-grid {
      grid-template-columns: repeat(2, minmax(0, 1fr));
    }
  }
</style>
<script>
(function () {
  "use strict";

  var CONTROLS_ID = "fluidnc-custom-controls";
  var MACHINE_PANEL_ID = "fluidnc-machine-panel";
  var POSITION_ID = "fluidnc-a-axis-position";
  var SIDE_ID = "fluidnc-a-axis-side";
  var TARGET_ID = "fluidnc-a-axis-target";
  var MESSAGE_ID = "fluidnc-a-axis-message";
  var STORAGE_KEY = "fluidncFlipBoardPosition";
  var ATC_CONTROLS_ID = "fluidnc-atc-controls";
  var ATC_TOOL_ID = "fluidnc-atc-tool-number";
  var ATC_MESSAGE_ID = "fluidnc-atc-message";
  var commandPending = false;
  var atcCommandPending = false;
  var statusRequestPending = false;
  var atcStatusRequestPending = false;
  var lastKnownA = null;
  var lastKnownTool = null;

  function parsePosition(value) {
    var parsed = parseFloat(String(value == null ? "" : value).replace(",", "."));
    return Number.isFinite(parsed) ? parsed : null;
  }

  function readDisplayedA() {
    if (window.WPOS && window.WPOS.length > 3) {
      var globalPosition = parsePosition(window.WPOS[3]);
      if (globalPosition !== null) return globalPosition;
    }

    var headers = document.querySelectorAll("#jogPanel .jog-position-sub-header");
    for (var i = 0; i < headers.length; i++) {
      var header = (headers[i].textContent || "").replace(/\s+/g, " ").trim();
      if (!/^WPos\s*A$/i.test(header)) continue;

      var row = headers[i].parentElement;
      var value = row && row.querySelector(".jog-position-value");
      var domPosition = value ? parsePosition(value.textContent) : null;
      if (domPosition !== null) return domPosition;
    }

    return null;
  }

  function statusVector(status, name) {
    var match = new RegExp("(?:^|[<|])" + name + ":([^|>\\r\\n]+)", "i").exec(status);
    if (!match) return null;
    return match[1].split(",").map(parsePosition);
  }

  function parseStatusA(status) {
    var wpos = statusVector(status, "WPos");
    if (wpos && wpos.length > 3 && wpos[3] !== null) return wpos[3];

    var mpos = statusVector(status, "MPos");
    var wco = statusVector(status, "WCO");
    if (mpos && wco && mpos.length > 3 && wco.length > 3 &&
        mpos[3] !== null && wco[3] !== null) {
      return mpos[3] - wco[3];
    }
    return null;
  }

  function parseStatusTool(status) {
    var gcMatch = /\[GC:[^\]]*\bT(\d+)\b/i.exec(status);
    if (gcMatch) return Number(gcMatch[1]);

    var statusMatch = /(?:^|[<|])T:(\d+)(?:[|>]|$)/i.exec(status);
    return statusMatch ? Number(statusMatch[1]) : null;
  }

  function consumeRealtimeStatus(data) {
    if (typeof data === "string") {
      var position = parseStatusA(data);
      if (position !== null) {
        lastKnownA = position;
        updateAStatus();
      }
      var tool = parseStatusTool(data);
      if (tool !== null) {
        lastKnownTool = tool;
        updateAtcStatus();
      }
      return;
    }

    if (data instanceof ArrayBuffer) {
      consumeRealtimeStatus(new TextDecoder("utf-8").decode(data));
    }
  }

  function installWebSocketMonitor() {
    var NativeWebSocket = window.WebSocket;
    if (!NativeWebSocket || window.__fluidncWebSocketMonitored) return;

    window.__fluidncWebSocketMonitored = true;
    window.WebSocket = new Proxy(NativeWebSocket, {
      construct: function (Target, args) {
        var socket = Reflect.construct(Target, args);
        socket.addEventListener("message", function (event) {
          consumeRealtimeStatus(event.data);
        });
        return socket;
      }
    });
  }

  installWebSocketMonitor();

  function requestAStatus() {
    if (statusRequestPending) return;
    statusRequestPending = true;
    fetch(commandUrl("?"), {
      method: "GET",
      credentials: "same-origin",
      cache: "no-store"
    }).then(function (response) {
      return response.text();
    }).then(function (status) {
      var position = parseStatusA(status);
      if (position !== null) lastKnownA = position;
    }).catch(function () {
      // WebUI DOM remains the primary source when the status endpoint is busy.
    }).finally(function () {
      statusRequestPending = false;
    });
  }

  function commandUrl(command) {
    return new URL("command?plain=" + encodeURIComponent(command), document.baseURI).toString();
  }

  function sendCommand(command) {
    return fetch(commandUrl(command), {
      method: "GET",
      credentials: "same-origin",
      cache: "no-store"
    }).then(function (response) {
      return response.text().then(function (message) {
        if (!response.ok || /(?:error:|alarm:|\[msg:err)/i.test(message)) {
          throw new Error(message.trim() || ("HTTP " + response.status));
        }
        return message;
      });
    });
  }

  function requestAtcStatus() {
    if (atcStatusRequestPending || atcCommandPending) return;
    atcStatusRequestPending = true;
    sendCommand("$G").then(function (status) {
      var tool = parseStatusTool(status);
      if (tool !== null) {
        lastKnownTool = tool;
        updateAtcStatus();
      }
    }).catch(function () {
      // A later WebSocket modal report can still update the tool number.
    }).finally(function () {
      atcStatusRequestPending = false;
    });
  }

  function setAtcMessage(message, isError) {
    var element = document.getElementById(ATC_MESSAGE_ID);
    if (!element) return;
    element.textContent = message || "";
    element.dataset.error = isError ? "true" : "false";
  }

  function setAtcPending(pending) {
    atcCommandPending = pending;
    var controls = document.querySelectorAll("#" + ATC_CONTROLS_ID + " .fluidnc-atc-command");
    for (var i = 0; i < controls.length; i++) controls[i].disabled = pending;
  }

  function updateAtcStatus() {
    var element = document.getElementById(ATC_TOOL_ID);
    if (!element) return;
    element.textContent = lastKnownTool === null ? "--" : "T" + lastKnownTool;
  }

  function runAtcCommand(command, pendingMessage, successMessage, resultingTool, confirmation) {
    if (atcCommandPending) return;
    if (confirmation && !window.confirm(confirmation)) return;

    setAtcPending(true);
    setAtcMessage(pendingMessage, false);
    sendCommand(command).then(function (response) {
      var reportedTool = parseStatusTool(response);
      if (reportedTool !== null) lastKnownTool = reportedTool;
      if (resultingTool !== null && resultingTool !== undefined) lastKnownTool = resultingTool;
      updateAtcStatus();
      setAtcMessage(successMessage, false);
    }).catch(function (error) {
      setAtcMessage("命令失败：" + error.message, true);
      console.error("ATC command failed:", command, error);
    }).finally(function () {
      setAtcPending(false);
      requestAtcStatus();
    });
  }

  function createAtcButton(label, className, handler, disableWhileBusy) {
    var button = document.createElement("button");
    button.type = "button";
    button.className = "btn " + className + (disableWhileBusy === false ? "" : " fluidnc-atc-command");
    button.textContent = label;
    button.addEventListener("click", handler);
    return button;
  }

  function changeTool(tool) {
    var description = tool === 0 ? "退回当前刀具并让主轴保持空刀" : "自动换到 T" + tool;
    runAtcCommand(
      "T" + tool + " M6",
      description + "，请勿操作机器…",
      description + "完成",
      tool,
      "确认" + description + "？\n\n执行前必须完成回零，并确认刀架区域没有障碍物。"
    );
  }

  function setCurrentTool(tool) {
    runAtcCommand(
      "M61 Q" + tool,
      "正在设置当前刀号…",
      "当前刀号已设置为 T" + tool + "（未执行机械动作）",
      tool
    );
  }

  function pushrodDuration() {
    var input = document.getElementById("fluidnc-atc-pushrod-seconds");
    var seconds = input ? Number(input.value) : NaN;
    if (!Number.isFinite(seconds) || seconds <= 0 || seconds > 60) {
      setAtcMessage("推杆动作时间必须大于 0 且不超过 60 秒", true);
      return null;
    }
    try { localStorage.setItem("fluidncAtcPushrodSeconds", String(seconds)); } catch (error) {}
    return seconds;
  }

  function runPushrod(action) {
    var seconds = pushrodDuration();
    if (seconds === null) return;
    var releasing = action === 1;
    runAtcCommand(
      "M100 P" + action + " Q" + seconds.toFixed(3),
      releasing ? "推杆正在松刀…" : "推杆正在夹刀…",
      releasing ? "松刀动作完成，输出已关闭" : "夹刀动作完成，输出已关闭"
    );
  }

  function stopPushrod() {
    sendCommand("M100 P0").then(function () {
      setAtcMessage("已发送推杆停止命令", false);
    }).catch(function (error) {
      setAtcMessage("停止命令失败：" + error.message, true);
    });
  }

  function setMessage(message, isError) {
    var element = document.getElementById(MESSAGE_ID);
    if (!element) return;
    element.textContent = message || "";
    element.dataset.error = isError ? "true" : "false";
  }

  function setCommandPending(pending) {
    commandPending = pending;
    var controls = document.querySelectorAll("#" + CONTROLS_ID + " .fluidnc-a-command");
    for (var i = 0; i < controls.length; i++) controls[i].disabled = pending;
  }

  function moveA(deltaA) {
    deltaA = Number(deltaA);
    if (!Number.isFinite(deltaA) || deltaA === 0 || deltaA < -360 || deltaA > 360) {
      setMessage("请输入 -360 到 360 之间且不为 0 的 A 轴相对位移", true);
      return;
    }
    if (commandPending) return;

    setCommandPending(true);
    setMessage("正在发送相对位移 A" + deltaA.toFixed(3) + "…", false);
    sendCommand("G0 A" + deltaA).then(function () {
      try { localStorage.setItem(STORAGE_KEY, String(deltaA)); } catch (error) {}
      setMessage("已发送相对位移 A" + deltaA.toFixed(3), false);
    }).catch(function (error) {
      setMessage("A 轴命令失败：" + error.message, true);
      console.error("A axis command failed:", error);
    }).finally(function () {
      setCommandPending(false);
    });
  }

  function flipBoard() {
    moveA(182);
  }

  function createCommandButton(label, className, handler) {
    var button = document.createElement("button");
    button.type = "button";
    button.className = "btn fluidnc-a-command " + className;
    button.textContent = label;
    button.addEventListener("click", handler);
    return button;
  }

  function addOutputSwitch(container, gpio, outputNumber, switchName, peerOutputNumber) {
    var storageKey = "fluidncGPIO" + gpio;
    var label = document.createElement("label");
    var input = document.createElement("input");
    var icon = document.createElement("i");
    var text = document.createElement("span");

    label.className = "form-switch fluidnc-io-switch";
    label.title = switchName + " - GPIO" + gpio;
    input.type = "checkbox";
    try { input.checked = localStorage.getItem(storageKey) === "1"; } catch (error) {}
    icon.className = "form-icon";

    var electromagnetInputs = window.__fluidncElectromagnets ||
                              (window.__fluidncElectromagnets = {});
    electromagnetInputs[outputNumber] = input;

    function updateText() {
      text.textContent = switchName + "：" + (input.checked ? "吸合" : "断开");
    }

    input.addEventListener("change", function () {
      var requestedState = input.checked;
      input.disabled = true;

      var peerInput = electromagnetInputs[peerOutputNumber];
      if (requestedState && peerInput) {
        peerInput.disabled = true;
      }

      updateText();

      var closePeer = Promise.resolve();
      if (requestedState && peerInput && peerInput.checked) {
        closePeer = sendCommand("M65 P" + peerOutputNumber).then(function () {
          peerInput.checked = false;
          try { localStorage.setItem("fluidncGPIO" + (peerOutputNumber === 0 ? 16 : 17), "0"); } catch (error) {}
        });
      }

      closePeer.then(function () {
        return sendCommand((requestedState ? "M64" : "M65") + " P" + outputNumber);
      }).then(function () {
        try { localStorage.setItem(storageKey, requestedState ? "1" : "0"); } catch (error) {}
      }).catch(function (error) {
        input.checked = !requestedState;
        updateText();
        console.error(switchName + " command failed:", error);
      }).finally(function () {
        input.disabled = false;
        if (peerInput) peerInput.disabled = false;
      });
    });

    updateText();
    label.appendChild(input);
    label.appendChild(icon);
    label.appendChild(text);
    container.appendChild(label);
  }

  function updateAStatus() {
    var positionElement = document.getElementById(POSITION_ID);
    var sideElement = document.getElementById(SIDE_ID);
    if (!positionElement || !sideElement) return;

    var position = readDisplayedA();
    if (position === null) {
      position = lastKnownA;
      requestAStatus();
    } else {
      lastKnownA = position;
    }

    if (position === null) {
      positionElement.textContent = "--";
      sideElement.textContent = "等待状态";
      return;
    }

    positionElement.textContent = position.toFixed(3);
    sideElement.textContent = "相对累计";
  }

  function addAtcControls(panel) {
    if (document.getElementById(ATC_CONTROLS_ID)) return;

    var controls = document.createElement("section");
    controls.id = ATC_CONTROLS_ID;
    controls.setAttribute("aria-label", "自动换刀调试");

    var header = document.createElement("div");
    header.className = "fluidnc-atc-header";
    var title = document.createElement("span");
    title.className = "fluidnc-atc-title";
    title.textContent = "自动换刀调试";
    var badge = document.createElement("span");
    badge.className = "label label-warning";
    badge.textContent = "ATC";
    header.appendChild(title);
    header.appendChild(badge);
    controls.appendChild(header);

    var current = document.createElement("div");
    current.className = "fluidnc-atc-current";
    var currentLabel = document.createElement("span");
    currentLabel.textContent = "控制器当前刀号";
    var currentTool = document.createElement("span");
    currentTool.id = ATC_TOOL_ID;
    currentTool.textContent = "--";
    current.appendChild(currentLabel);
    current.appendChild(currentTool);
    controls.appendChild(current);

    var warning = document.createElement("div");
    warning.className = "fluidnc-atc-warning";
    warning.textContent = "执行 M6 前请先完成 X/Y/Z 回零。换刀会自动移动主轴，确认刀架区域无人且无障碍物。";
    controls.appendChild(warning);

    var toolGrid = document.createElement("div");
    toolGrid.className = "fluidnc-atc-tool-grid";
    toolGrid.appendChild(createAtcButton("退刀 T0", "btn-error", function () { changeTool(0); }));
    for (var tool = 1; tool <= 5; tool++) {
      (function (toolNumber) {
        toolGrid.appendChild(createAtcButton("换刀 T" + toolNumber, "btn-primary", function () {
          changeTool(toolNumber);
        }));
      })(tool);
    }
    controls.appendChild(toolGrid);

    var setCurrent = document.createElement("div");
    setCurrent.className = "fluidnc-atc-set-current";
    var selector = document.createElement("select");
    selector.className = "form-select fluidnc-atc-command";
    selector.setAttribute("aria-label", "设置当前刀号");
    for (var index = 0; index <= 5; index++) {
      var option = document.createElement("option");
      option.value = String(index);
      option.textContent = index === 0 ? "T0（主轴空刀）" : "T" + index;
      selector.appendChild(option);
    }
    var setButton = createAtcButton("仅设置刀号", "btn-secondary", function () {
      setCurrentTool(Number(selector.value));
    });
    setButton.title = "发送 M61，只修改控制器刀号，不移动机械结构";
    setCurrent.appendChild(selector);
    setCurrent.appendChild(setButton);
    controls.appendChild(setCurrent);

    var pushrodSettings = document.createElement("div");
    pushrodSettings.className = "fluidnc-atc-pushrod-settings";
    var durationLabel = document.createElement("label");
    durationLabel.setAttribute("for", "fluidnc-atc-pushrod-seconds");
    durationLabel.textContent = "推杆时间（秒）";
    var duration = document.createElement("input");
    duration.id = "fluidnc-atc-pushrod-seconds";
    duration.type = "number";
    duration.className = "form-input fluidnc-atc-command";
    duration.min = "0.001";
    duration.max = "60";
    duration.step = "0.1";
    try { duration.value = localStorage.getItem("fluidncAtcPushrodSeconds") || "1.0"; }
    catch (error) { duration.value = "1.0"; }
    pushrodSettings.appendChild(durationLabel);
    pushrodSettings.appendChild(duration);
    controls.appendChild(pushrodSettings);

    var pushrodActions = document.createElement("div");
    pushrodActions.className = "fluidnc-atc-pushrod-actions";
    pushrodActions.appendChild(createAtcButton("松刀", "btn-warning", function () { runPushrod(1); }));
    pushrodActions.appendChild(createAtcButton("停止推杆", "btn-error", stopPushrod, false));
    pushrodActions.appendChild(createAtcButton("夹刀", "btn-success", function () { runPushrod(2); }));
    controls.appendChild(pushrodActions);

    var message = document.createElement("div");
    message.id = ATC_MESSAGE_ID;
    message.setAttribute("aria-live", "polite");
    message.textContent = "可单独测试推杆，或执行完整的 Tn M6 换刀流程";
    controls.appendChild(message);

    panel.appendChild(controls);
    updateAtcStatus();
    requestAtcStatus();
  }

  function getMachinePanelBody() {
    var existing = document.getElementById(MACHINE_PANEL_ID);
    if (existing) {
      return existing.querySelector(".fluidnc-machine-panel-body");
    }

    var jogPanel = document.getElementById("jogPanel");
    if (!jogPanel || !jogPanel.parentNode) return null;

    var machinePanel = document.createElement("section");
    machinePanel.id = MACHINE_PANEL_ID;
    machinePanel.className = "panel panel-dashboard";
    machinePanel.setAttribute("aria-label", "翻板与换挡控制");

    var navbar = document.createElement("div");
    navbar.className = "navbar";
    var navbarSection = document.createElement("span");
    navbarSection.className = "navbar-section feather-icon-container";
    var title = document.createElement("strong");
    title.className = "text-ellipsis fluidnc-machine-panel-title";
    title.textContent = "翻板与换挡控制";
    navbarSection.appendChild(title);
    navbar.appendChild(navbarSection);
    machinePanel.appendChild(navbar);

    var body = document.createElement("div");
    body.className = "panel-body panel-body-dashboard fluidnc-machine-panel-body";
    machinePanel.appendChild(body);

    jogPanel.parentNode.insertBefore(machinePanel, jogPanel.nextSibling);
    return body;
  }

  function addControls() {
    var panel = getMachinePanelBody();
    if (!panel) return;

    var existingControls = document.getElementById(CONTROLS_ID);
    if (existingControls) {
      if (existingControls.parentNode !== panel) panel.appendChild(existingControls);
      var existingAtc = document.getElementById(ATC_CONTROLS_ID);
      if (existingAtc && existingAtc.parentNode !== panel) panel.appendChild(existingAtc);
      addAtcControls(panel);
      return;
    }

    var controls = document.createElement("div");
    controls.id = CONTROLS_ID;

    var header = document.createElement("div");
    header.className = "fluidnc-a-header";
    var title = document.createElement("span");
    title.className = "fluidnc-a-title";
    title.textContent = "A 轴监看与控制";
    var side = document.createElement("span");
    side.id = SIDE_ID;
    side.className = "label label-primary";
    side.textContent = "--";
    header.appendChild(title);
    header.appendChild(side);
    controls.appendChild(header);

    var monitor = document.createElement("div");
    monitor.className = "fluidnc-a-monitor";
    var position = document.createElement("span");
    position.id = POSITION_ID;
    position.textContent = "--";
    var unit = document.createElement("span");
    unit.className = "fluidnc-a-unit";
    unit.textContent = "°";
    monitor.appendChild(position);
    monitor.appendChild(unit);
    controls.appendChild(monitor);

    var actions = document.createElement("div");
    actions.className = "fluidnc-a-actions";
    actions.appendChild(createCommandButton("反向 182°", "btn-secondary", function () { moveA(-182); }));
    actions.appendChild(createCommandButton("翻转 182°", "btn-primary", flipBoard));
    actions.appendChild(createCommandButton("正向 182°", "btn-secondary", function () { moveA(182); }));
    controls.appendChild(actions);

    var targetRow = document.createElement("div");
    targetRow.className = "fluidnc-a-target-row";
    var target = document.createElement("input");
    target.id = TARGET_ID;
    target.type = "number";
    target.className = "form-input fluidnc-a-command";
    target.min = "-360";
    target.max = "360";
    target.step = "0.1";
    target.placeholder = "相对位移 -360–360°";
    var moveButton = createCommandButton("相对移动", "btn-success", function () { moveA(target.value); });
    target.addEventListener("keydown", function (event) {
      if (event.key === "Enter") moveA(target.value);
    });
    targetRow.appendChild(target);
    targetRow.appendChild(moveButton);
    controls.appendChild(targetRow);

    var message = document.createElement("div");
    message.id = MESSAGE_ID;
    message.setAttribute("aria-live", "polite");
    message.textContent = "A 轴仅使用相对位移，数值为累计步进位置";
    controls.appendChild(message);

    var ioRow = document.createElement("div");
    ioRow.className = "fluidnc-a-io-row";
    addOutputSwitch(ioRow, 16, 0, "左电磁铁", 1);
    addOutputSwitch(ioRow, 17, 1, "右电磁铁", 0);
    controls.appendChild(ioRow);
    panel.appendChild(controls);
    addAtcControls(panel);
    updateAStatus();
  }

  new MutationObserver(function () {
    addControls();
  }).observe(document.documentElement, {
    childList: true,
    subtree: true
  });
  addControls();
  updateAStatus();
  setInterval(updateAStatus, 500);
})();
</script>
<!-- fluidnc-flip-board-end -->'''


def customize(path: Path) -> None:
    html = gzip.decompress(path.read_bytes()).decode("utf-8")
    html = re.sub(
        re.escape(MARKER_START) + r".*?" + re.escape(MARKER_END),
        "",
        html,
        flags=re.DOTALL,
    )
    if not re.search(r"<head\b[^>]*>", html, flags=re.IGNORECASE):
        raise RuntimeError("WebUI3 asset does not contain a head element")
    html = re.sub(
        r"(<head\b[^>]*>)",
        lambda match: match.group(1) + CUSTOMIZATION,
        html,
        count=1,
        flags=re.IGNORECASE,
    )
    path.write_bytes(gzip.compress(html.encode("utf-8"), compresslevel=9, mtime=0))


if __name__ == "__main__":
    output_path = Path(sys.argv[1]) if len(sys.argv) > 1 else DEFAULT_WEBUI
    customize(output_path)
    print(f"Customized WebUI 3: {output_path.resolve()}")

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
  @media (max-width: 560px) {
    #fluidnc-custom-controls {
      padding: 0.4rem;
    }
    #fluidnc-custom-controls .fluidnc-a-target-row {
      align-items: stretch;
    }
  }
</style>
<script>
(function () {
  "use strict";

  var CONTROLS_ID = "fluidnc-custom-controls";
  var POSITION_ID = "fluidnc-a-axis-position";
  var SIDE_ID = "fluidnc-a-axis-side";
  var TARGET_ID = "fluidnc-a-axis-target";
  var MESSAGE_ID = "fluidnc-a-axis-message";
  var STORAGE_KEY = "fluidncFlipBoardPosition";
  var commandPending = false;
  var statusRequestPending = false;
  var lastKnownA = null;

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

  function consumeRealtimeStatus(data) {
    if (typeof data === "string") {
      var position = parseStatusA(data);
      if (position !== null) {
        lastKnownA = position;
        updateAStatus();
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

  function moveA(targetA) {
    targetA = Number(targetA);
    if (!Number.isFinite(targetA) || targetA < 0 || targetA > 182) {
      setMessage("请输入 0 到 182 之间的 A 轴角度", true);
      return;
    }
    if (commandPending) return;

    setCommandPending(true);
    setMessage("正在发送 A" + targetA.toFixed(3) + "…", false);
    sendCommand("G90 G0 A" + targetA).then(function () {
      try { localStorage.setItem(STORAGE_KEY, String(targetA)); } catch (error) {}
      setMessage("已发送目标位置 A" + targetA.toFixed(3), false);
    }).catch(function (error) {
      setMessage("A 轴命令失败：" + error.message, true);
      console.error("A axis command failed:", error);
    }).finally(function () {
      setCommandPending(false);
    });
  }

  function flipBoard() {
    var currentA = readDisplayedA();
    if (currentA === null) currentA = lastKnownA;
    if (currentA === null) {
      setMessage("尚未收到 A 轴位置，请稍后重试", true);
      requestAStatus();
      return;
    }
    moveA(Math.abs(currentA - 182) < Math.abs(currentA) ? 0 : 182);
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

    var side = "中间位置";
    if (Math.abs(position) <= 1) side = "A0 面";
    if (Math.abs(position - 182) <= 1) side = "A182 面";
    positionElement.textContent = position.toFixed(3);
    sideElement.textContent = side;
  }

  function addControls() {
    if (document.getElementById(CONTROLS_ID)) return;

    var panel = document.querySelector("#jogPanel .panel-body") ||
                document.querySelector("#jogPanel .card-body") ||
                document.querySelector("#jogPanel");
    if (!panel) return;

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
    actions.appendChild(createCommandButton("定位 A0", "btn-secondary", function () { moveA(0); }));
    actions.appendChild(createCommandButton("翻转", "btn-primary", flipBoard));
    actions.appendChild(createCommandButton("定位 A182", "btn-secondary", function () { moveA(182); }));
    controls.appendChild(actions);

    var targetRow = document.createElement("div");
    targetRow.className = "fluidnc-a-target-row";
    var target = document.createElement("input");
    target.id = TARGET_ID;
    target.type = "number";
    target.className = "form-input fluidnc-a-command";
    target.min = "0";
    target.max = "182";
    target.step = "0.1";
    target.placeholder = "自定义角度 0–182°";
    var moveButton = createCommandButton("移动", "btn-success", function () { moveA(target.value); });
    target.addEventListener("keydown", function (event) {
      if (event.key === "Enter") moveA(target.value);
    });
    targetRow.appendChild(target);
    targetRow.appendChild(moveButton);
    controls.appendChild(targetRow);

    var message = document.createElement("div");
    message.id = MESSAGE_ID;
    message.setAttribute("aria-live", "polite");
    message.textContent = "A 轴位置每 500 ms 更新";
    controls.appendChild(message);

    var ioRow = document.createElement("div");
    ioRow.className = "fluidnc-a-io-row";
    addOutputSwitch(ioRow, 16, 0, "左电磁铁", 1);
    addOutputSwitch(ioRow, 17, 1, "右电磁铁", 0);
    controls.appendChild(ioRow);
    panel.appendChild(controls);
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

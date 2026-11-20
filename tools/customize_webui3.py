"""Add the Flip Board control to a WebUI3 index.html.gz release asset."""

import gzip
import re
import sys
from pathlib import Path


DEFAULT_WEBUI = Path(__file__).resolve().parents[1] / "FluidNC" / "data" / "index.html.gz"
MARKER_START = "<!-- fluidnc-flip-board-start -->"
MARKER_END = "<!-- fluidnc-flip-board-end -->"

CUSTOMIZATION = r'''<!-- fluidnc-flip-board-start -->
<script>
(function () {
  "use strict";

  var CONTROLS_ID = "fluidnc-custom-controls";
  var STATUS_ID = "fluidnc-a-axis-status";
  var STORAGE_KEY = "fluidncFlipBoardPosition";

  function readDisplayedA() {
    if (typeof WPOS !== "undefined" && WPOS && Number.isFinite(WPOS[3])) {
      return WPOS[3];
    }

    var cards = document.querySelectorAll("#jogPanel .jog-position-ctrl");
    for (var i = 0; i < cards.length; i++) {
      var cardText = (cards[i].textContent || "");
      if (/WPos\s*A|A\s*WPos/i.test(cardText)) {
        var value = cards[i].querySelector(".jog-position-clickable") ||
                    cards[i].querySelector(".jog-position-value");
        var parsed = value ? parseFloat(value.textContent) : NaN;
        if (Number.isFinite(parsed)) return parsed;

        var numbers = cardText.match(/-?(?:\d+(?:\.\d*)?|\.\d+)/g);
        if (numbers && numbers.length) {
          parsed = parseFloat(numbers[numbers.length - 1]);
          if (Number.isFinite(parsed)) return parsed;
        }
      }
    }

    try {
      var saved = Number(localStorage.getItem(STORAGE_KEY));
      if (saved === 0 || saved === 182) return saved;
    } catch (error) {}
    return 0;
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

  function flipBoard(event) {
    var button = event.currentTarget;
    var currentA = readDisplayedA();
    var targetA = Math.abs(currentA - 182) < Math.abs(currentA) ? 0 : 182;
    var command = "G90 G0 A" + targetA;

    button.disabled = true;
    button.classList.add("loading");
    sendCommand(command).then(function () {
      try { localStorage.setItem(STORAGE_KEY, String(targetA)); } catch (error) {}
    }).catch(function (error) {
      console.error("Flip Board command failed:", error);
    }).finally(function () {
      button.disabled = false;
      button.classList.remove("loading");
    });
  }

  function addOutputSwitch(container, gpio, outputNumber) {
    var storageKey = "fluidncGPIO" + gpio;
    var label = document.createElement("label");
    var input = document.createElement("input");
    var icon = document.createElement("i");
    var text = document.createElement("span");

    label.className = "form-switch m-1";
    label.title = "GPIO" + gpio + " output level";
    input.type = "checkbox";
    try { input.checked = localStorage.getItem(storageKey) === "1"; } catch (error) {}
    icon.className = "form-icon";

    function updateText() {
      text.textContent = "IO" + gpio + ": " + (input.checked ? "HIGH" : "LOW");
    }

    input.addEventListener("change", function () {
      var requestedState = input.checked;
      var command = (requestedState ? "M64" : "M65") + " P" + outputNumber;
      input.disabled = true;
      updateText();
      sendCommand(command).then(function () {
        try { localStorage.setItem(storageKey, requestedState ? "1" : "0"); } catch (error) {}
      }).catch(function (error) {
        input.checked = !requestedState;
        updateText();
        console.error("IO" + gpio + " command failed:", error);
      }).finally(function () {
        input.disabled = false;
      });
    });

    updateText();
    label.appendChild(input);
    label.appendChild(icon);
    label.appendChild(text);
    container.appendChild(label);
  }

  function updateAStatus() {
    var status = document.getElementById(STATUS_ID);
    if (!status) return;

    var position = readDisplayedA();
    var side = position < 91 ? "A0" : "A182";
    status.textContent = "A轴: " + position.toFixed(3) + "  " + side;
    status.title = "Jog页面实时工作坐标；位置接近0或182时判定对应侧";
  }

  function addControls() {
    if (document.getElementById(CONTROLS_ID)) return;

    var panel = document.querySelector("#jogPanel .jog-extra-buttons-container") ||
                document.querySelector("#jogPanel .jog-buttons-container-horizontal");
    if (!panel) return;

    var controls = document.createElement("div");
    controls.id = CONTROLS_ID;
    controls.style.display = "flex";
    controls.style.alignItems = "center";
    controls.style.flexWrap = "wrap";

    var status = document.createElement("span");
    status.id = STATUS_ID;
    status.className = "label label-primary m-1";
    status.style.padding = "0.4rem 0.6rem";
    status.style.fontWeight = "600";
    status.text = "A轴: --";
    status.textContent = "A轴: --";
    controls.appendChild(status);

    var button = document.createElement("button");
    button.id = "fluidnc-flip-board";
    button.type = "button";
    button.className = "btn btn-primary m-1 tooltip";
    button.setAttribute("data-tooltip", "Toggle A axis between A0 and A182");
    button.textContent = "Flip Board";
    button.addEventListener("click", flipBoard);
    controls.appendChild(button);

    addOutputSwitch(controls, 16, 0);
    addOutputSwitch(controls, 17, 1);
    panel.appendChild(controls);
    updateAStatus();
  }

  new MutationObserver(function () {
    addControls();
    updateAStatus();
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
    if "</body>" not in html:
        raise RuntimeError("WebUI3 asset does not contain a closing body element")
    html = html.replace("</body>", CUSTOMIZATION + "</body>", 1)
    path.write_bytes(gzip.compress(html.encode("utf-8"), compresslevel=9, mtime=0))


if __name__ == "__main__":
    customize(Path(sys.argv[1]) if len(sys.argv) > 1 else DEFAULT_WEBUI)

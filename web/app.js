// CAN Decoder UI - front end logic.
//
// This file only talks to the server's /decode endpoint over HTTP.
// It does not decode anything itself - all DBC/ASC parsing and
// signal decoding happens in the existing C++ code
// (DBCParser / ASCParser / Decoder), unchanged.

const form = document.getElementById("decode-form");
const dbcInput = document.getElementById("dbc-input");
const ascInput = document.getElementById("asc-input");
const decodeBtn = document.getElementById("decode-btn");
const statusEl = document.getElementById("status");
const connStatusEl = document.getElementById("conn-status");
const summaryBox = document.getElementById("summary-box");
const summaryText = document.getElementById("summary-text");
const resultsBox = document.getElementById("results-box");
const resultsTable = document.getElementById("results-table");
const downloadBtn = document.getElementById("download-btn");

let lastCsvText = "";

// Startup connectivity check.
//
// This never blocks rendering: the static HTML/CSS above is already on
// screen before this runs, and the request aborts after a short timeout.
// If the decoder server is not reachable the user gets a clear message
// instead of an endless blank/loading screen.
function setConnStatus(className, text) {
    connStatusEl.textContent = text;
    connStatusEl.className = "conn " + className;
}

async function checkServerConnection() {
    setConnStatus("checking", "Checking connection to decoder server...");

    const controller = new AbortController();
    const timer = setTimeout(() => controller.abort(), 4000);

    try {
        const res = await fetch("/health", { signal: controller.signal });
        if (res.ok) {
            setConnStatus("ok", "Connected to decoder server.");
        } else {
            setConnStatus("error",
                "Server not responding correctly. The page loaded, but decoding needs the decoder server.");
        }
    } catch (err) {
        setConnStatus("error",
            "Cannot reach the decoder server. The page loaded offline - decoding requires the server to be running.");
    } finally {
        clearTimeout(timer);
    }
}

checkServerConnection();

form.addEventListener("submit", async (event) => {
    event.preventDefault();

    resultsBox.classList.add("hidden");
    summaryBox.classList.add("hidden");
    statusEl.textContent = "Decoding...";
    decodeBtn.disabled = true;

    const formData = new FormData();
    formData.append("dbc", dbcInput.files[0]);
    formData.append("asc", ascInput.files[0]);

    try {
        const response = await fetch("/decode", {
            method: "POST",
            body: formData,
        });

        const csvText = await response.text();
        const summaryHeader = response.headers.get("X-Decode-Summary");

        if (summaryHeader) {
            summaryText.textContent = atob(summaryHeader);
            summaryBox.classList.remove("hidden");
        }

        if (!response.ok) {
            statusEl.textContent = "Decode failed - see summary above for details.";
            decodeBtn.disabled = false;
            return;
        }

        lastCsvText = csvText;
        renderCsvAsTable(csvText);
        resultsBox.classList.remove("hidden");
        statusEl.textContent = "Done.";
    } catch (err) {
        statusEl.textContent = "ERROR: could not reach the decoder server.";
    } finally {
        decodeBtn.disabled = false;
    }
});

downloadBtn.addEventListener("click", () => {
    if (!lastCsvText) {
        return;
    }
    const blob = new Blob([lastCsvText], { type: "text/csv" });
    const url = URL.createObjectURL(blob);
    const a = document.createElement("a");
    a.href = url;
    a.download = "output.csv";
    a.click();
    URL.revokeObjectURL(url);
});

// Renders plain CSV text (no quoted/escaped fields, matching
// OutputWriter's simple comma-separated format) as an HTML table.
function renderCsvAsTable(csvText) {
    const lines = csvText.trim().split("\n");
    resultsTable.innerHTML = "";

    if (lines.length === 0) {
        return;
    }

    const headerRow = document.createElement("tr");
    lines[0].split(",").forEach((col) => {
        const th = document.createElement("th");
        th.textContent = col;
        headerRow.appendChild(th);
    });
    resultsTable.appendChild(headerRow);

    for (let i = 1; i < lines.length; i++) {
        if (lines[i].trim() === "") {
            continue;
        }
        const row = document.createElement("tr");
        lines[i].split(",").forEach((val) => {
            const td = document.createElement("td");
            td.textContent = val;
            row.appendChild(td);
        });
        resultsTable.appendChild(row);
    }
}

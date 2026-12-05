// =========================
// KONFIGURASI MQTT & STORAGE
// =========================
const MQTT_BROKER = "wss://broker.emqx.io:8084/mqtt";
const MQTT_TOPIC = "ArHydroSense/data";
const STORAGE_KEY = "arhydrosense_history_v1";
const MAX_STORED_RECORDS = 500; // batas data tersimpan di localStorage
const MAX_CHART_POINTS = 50; // jumlah titik tampil di grafik

const clientId =
  "dashboard-ArHydroSense-" + Math.random().toString(16).substring(2, 10);

const client = mqtt.connect(MQTT_BROKER, {
  clientId: clientId,
  clean: true,
  connectTimeout: 10000,
  reconnectPeriod: 3000,
});

let lastReceivedAt = null;

// =========================
// FUNGSI PENYIMPANAN (LOCALSTORAGE)
// =========================
function loadSavedHistory() {
  try {
    const raw = localStorage.getItem(STORAGE_KEY);
    if (!raw) return [];
    const parsed = JSON.parse(raw);
    return Array.isArray(parsed) ? parsed : [];
  } catch (err) {
    console.error("Gagal memuat data dari localStorage:", err);
    return [];
  }
}

function saveHistory(records) {
  try {
    const trimmed = records.slice(-MAX_STORED_RECORDS);
    localStorage.setItem(STORAGE_KEY, JSON.stringify(trimmed));
    return trimmed;
  } catch (err) {
    console.error("Gagal menyimpan data ke localStorage:", err);
    return records;
  }
}

let historyData = loadSavedHistory();

// =========================
// GRAFIK KELEMBAPAN
// =========================
const ctx = document.getElementById("soilChart");

const soilChart = new Chart(ctx, {
  type: "line",
  data: {
    labels: [],
    datasets: [
      {
        label: "Kelembapan Tanah (%)",
        data: [],
        borderColor: "#16a34a",
        backgroundColor: "rgba(22,163,74,0.12)",
        fill: true,
        tension: 0.35,
      },
    ],
  },
  options: {
    responsive: true,
    scales: {
      y: {
        min: 0,
        max: 100,
        title: {
          display: true,
          text: "Kelembapan (%)",
        },
      },
    },
  },
});

// =========================
// RENDER UI DARI DATA
// =========================
function updateSavedCount() {
  const countEl = document.getElementById("savedCount");
  if (countEl) {
    countEl.textContent = historyData.length;
  }
}

function renderRecordToUI(record, isLiveUpdate = false) {
  document.getElementById("soil").textContent = record.soil;
  document.getElementById("rawSoil").textContent = record.soil_raw;

  const pumpElement = document.getElementById("pump");
  pumpElement.textContent = record.pump;
  pumpElement.className =
    record.pump === "NYALA" ? "pump pump-on" : "pump pump-off";

  document.getElementById("systemStatus").textContent = record.status;
  document.getElementById("lastUpdate").textContent = record.timeLabel;

  const dataStatusEl = document.getElementById("dataStatus");
  if (isLiveUpdate) {
    dataStatusEl.textContent = "Menerima data";
    dataStatusEl.className = "status online";
  } else {
    dataStatusEl.textContent = "Data tersimpan (riwayat)";
    dataStatusEl.className = "status offline";
  }
}

function refreshChartFromHistory() {
  const recent = historyData.slice(-MAX_CHART_POINTS);
  soilChart.data.labels = recent.map((item) => item.timeLabel);
  soilChart.data.datasets[0].data = recent.map((item) => item.soil);
  soilChart.update("none");
}

function restoreDashboardState() {
  updateSavedCount();
  if (historyData.length > 0) {
    const latest = historyData[historyData.length - 1];
    renderRecordToUI(latest, false);
    refreshChartFromHistory();
  }
}

// Pulihkan data saat halaman pertama kali dibuka / di-refresh
restoreDashboardState();

// =========================
// TOMBOL RESET & EXPORT CSV
// =========================
document.getElementById("btnResetData").addEventListener("click", function () {
  const yakin = confirm("Hapus semua data tersimpan di browser?");
  if (!yakin) return;

  historyData = [];
  localStorage.removeItem(STORAGE_KEY);
  updateSavedCount();

  document.getElementById("soil").textContent = "--";
  document.getElementById("rawSoil").textContent = "--";
  const pumpElement = document.getElementById("pump");
  pumpElement.textContent = "MENUNGGU";
  pumpElement.className = "pump pump-off";
  document.getElementById("systemStatus").textContent =
    "Menunggu data ESP32...";
  document.getElementById("lastUpdate").textContent = "Belum tersedia";

  const dataStatusEl = document.getElementById("dataStatus");
  dataStatusEl.textContent = "Belum ada data";
  dataStatusEl.className = "status offline";

  soilChart.data.labels = [];
  soilChart.data.datasets[0].data = [];
  soilChart.update("none");
});

document.getElementById("btnExportCsv").addEventListener("click", function () {
  if (historyData.length === 0) {
    alert("Belum ada data tersimpan untuk di-export.");
    return;
  }

  const header = [
    "timestamp",
    "waktu",
    "soil_persen",
    "soil_raw",
    "pump",
    "status",
  ];
  const rows = historyData.map((item) => [
    `"${item.timestamp}"`,
    `"${item.timeLabel}"`,
    item.soil,
    item.soil_raw,
    `"${item.pump}"`,
    `"${item.status.replace(/"/g, '""')}"`,
  ]);

  const csvContent = [header.join(","), ...rows.map((r) => r.join(","))].join(
    "\n",
  );

  const blob = new Blob([csvContent], { type: "text/csv;charset=utf-8;" });
  const url = URL.createObjectURL(blob);
  const a = document.createElement("a");
  a.href = url;
  a.download = `arhydrosense-log-${new Date().toISOString().slice(0, 10)}.csv`;
  a.click();
  URL.revokeObjectURL(url);
});

// =========================
// STATUS KONEKSI MQTT
// =========================
client.on("connect", function () {
  console.log("MQTT Connected!");
  const mqttEl = document.getElementById("mqttStatus");
  mqttEl.textContent = "Terhubung";
  mqttEl.className = "status online";

  client.subscribe(MQTT_TOPIC, function (err) {
    if (!err) {
      console.log("Subscribe:", MQTT_TOPIC);
    } else {
      console.error("Subscribe gagal:", err);
    }
  });
});

client.on("reconnect", function () {
  const mqttEl = document.getElementById("mqttStatus");
  mqttEl.textContent = "Menghubungkan ulang...";
  mqttEl.className = "status offline";
});

client.on("error", function (error) {
  console.error("MQTT Error:", error);
});

client.on("offline", function () {
  const mqttEl = document.getElementById("mqttStatus");
  mqttEl.textContent = "Offline";
  mqttEl.className = "status offline";
});

// =========================
// MENERIMA & MENYIMPAN DATA ESP32
// =========================
client.on("message", function (topic, message) {
  try {
    const data = JSON.parse(message.toString());

    if (
      !Number.isFinite(data.soil) ||
      !Number.isFinite(data.soil_raw) ||
      !["NYALA", "MATI"].includes(data.pump) ||
      typeof data.status !== "string"
    ) {
      throw new Error("Format data tidak sesuai");
    }

    const now = new Date();
    lastReceivedAt = Date.now();

    const record = {
      timestamp: now.toISOString(),
      timeLabel: now.toLocaleTimeString("id-ID"),
      soil: data.soil,
      soil_raw: data.soil_raw,
      pump: data.pump,
      status: data.status,
    };

    historyData.push(record);
    historyData = saveHistory(historyData);
    updateSavedCount();

    renderRecordToUI(record, true);
    refreshChartFromHistory();
  } catch (error) {
    console.error("Data tidak valid:", error);
  }
});

// =========================
// DETEKSI DATA TERHENTI
// =========================
setInterval(function () {
  if (!client.connected || !lastReceivedAt) {
    return;
  }

  if (Date.now() - lastReceivedAt > 15000) {
    const dataStatusEl = document.getElementById("dataStatus");
    dataStatusEl.textContent = "Data terhenti";
    dataStatusEl.className = "status offline";
  }
}, 3000);

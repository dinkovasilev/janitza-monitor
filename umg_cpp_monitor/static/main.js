let currentData = [];
let modbus_refresh_seconds = 10; // стойност по подразбиране, ще се презапише от loadSettings()


async function loadSettings() {
    try {
        const res = await fetch('/api/settings');
        if (!res.ok) throw new Error(`HTTP ${res.status}`);
        const settings = await res.json();
        if (settings.modbus_refresh_seconds) {
            modbus_refresh_seconds = settings.modbus_refresh_seconds;
            console.log("modbus_refresh_seconds =", modbus_refresh_seconds);
        }
    } catch (err) {
        console.error("Грешка при зареждане на settings:", err);
    }
}



function fetchData() {
    const from = document.getElementById("from").value;
    const to = document.getElementById("to").value;

    if (!from || !to) {
        alert("Попълни и двете дати.");
        return;
    }

    const url = `/api/data?from=${from}&to=${to}&format=json`;

    fetch(url)
        .then(response => response.json())
        .then(data => {
            currentData = data;
            renderSummary(data);
            renderMeasurementTable(data);
        })
        .catch(err => {
            document.getElementById("result").innerText = "Грешка при зареждане: " + err;
        });
}

function renderSummary(data) {
    const unit = parseFloat(document.getElementById("unitSelector").value);

    let sum_pps = 0, sum_grid = 0, sum_export = 0, sum_import = 0, sum_consumption = 0;
    data.forEach(m => {
        sum_pps += m.pps_power;
        sum_grid += m.grid_power;
        sum_export += m.exporting;
        sum_import += m.importing;
        sum_consumption += m.self_consumption;
    });

    const summaryHTML = `
        <h3> За периода: </h3>
        <table border="1">
            <tr><th>ФЕЦ</th><th>Мрежа</th><th>Продажба</th><th>Покупка</th><th>Потребление</th></tr>
            <tr style="font-weight:bold; background-color:#f0f0f0">
                <td>${(sum_pps * unit).toFixed(2)}</td>
                <td>${(sum_grid * unit).toFixed(2)}</td>
                <td>${(sum_export * unit).toFixed(2)}</td>
                <td>${(sum_import * unit).toFixed(2)}</td>
                <td>${(sum_consumption * unit).toFixed(2)}</td>
            </tr>
        </table>
    `;
    document.getElementById("summary").innerHTML = summaryHTML;
}

function renderMeasurementTable(data) {
    const unit = parseFloat(document.getElementById("unitSelector").value);
    let html = `
        <table border="1">
            <tr>
                <th>Дата</th>
                <th>ФЕЦ</th>
                <th>Мрежа</th>
                <th>Продажба</th>
                <th>Покупка</th>
                <th>Потребление</th>
            </tr>
    `;

    data.forEach(m => {
        html += `
            <tr>
                <td>${m.timestamp}</td>
                <td>${(m.pps_power * unit).toFixed(2)}</td>
                <td>${(m.grid_power * unit).toFixed(2)}</td>
                <td>${(m.exporting * unit).toFixed(2)}</td>
                <td>${(m.importing * unit).toFixed(2)}</td>
                <td>${(m.self_consumption * unit).toFixed(2)}</td>
            </tr>
        `;
    });

    html += "</table>";
    document.getElementById("result").innerHTML = html;
}

async function loadCurrent() {
    const res = await fetch('/api/data?latest=1&format=json');
    const data = await res.json();

    if (!data || data.length === 0) {
        console.warn("Няма налични текущи данни от API.");
        return; // или можеш да покажеш "Няма данни" в интерфейса
    }

    const d = data[0];
    const unitFactor = parseFloat(unitSelector.value);
    const energyLabel = getUnitLabel();
    const powerLabel = energyLabel.slice(0, -1);

    const pps_power_w = d.pps_power * 3600 / modbus_refresh_seconds;
    const self_consumption_w = d.self_consumption * 3600 / modbus_refresh_seconds;
    const exporting_w = d.exporting * 3600 / modbus_refresh_seconds;
    const importing_w = d.importing * 3600 / modbus_refresh_seconds;

    document.getElementById('pps_power').textContent = (pps_power_w * unitFactor).toFixed(2) + " " + powerLabel;
    document.getElementById('self_consumption').textContent = (self_consumption_w * unitFactor).toFixed(2) + " " + powerLabel;
    document.getElementById('exporting').textContent = (exporting_w * unitFactor).toFixed(2) + " " + powerLabel;
    document.getElementById('importing').textContent = (importing_w * unitFactor).toFixed(2) + " " + powerLabel;
}



function getUnitLabel() {
    const val = parseFloat(document.getElementById("unitSelector").value);
    if (val === 1) return "Wh";
    if (val === 0.001) return "kWh";
    if (val === 0.000001) return "MWh";
    return "";
}

function loadTotals() {
    fetch("/api/totals")
        .then(res => res.json())
        .then(data => {
            const unit = parseFloat(document.getElementById("unitSelector").value);
            const label = getUnitLabel();
            document.getElementById("pps_total").textContent = (data.pps_power * unit).toFixed(2) + " " + label;
            document.getElementById("total_consumption").textContent = (data.self_consumption * unit).toFixed(2) + " " + label;
            document.getElementById("total_export").textContent = (data.exporting * unit).toFixed(2) + " " + label;
            document.getElementById("total_import").textContent = (data.importing * unit).toFixed(2) + " " + label;

        });
}

function loadChart() {
    let now = new Date();
    const now_to_local = now.toLocaleString();
    now = new Date(now_to_local);
    const to = now.toISOString().slice(0, 16);
    let fromDate = new Date(now.getTime() - 24 * 60 * 60 * 1000);
    const yesterday_to_local = fromDate.toISOString();
    fromDate = new Date(yesterday_to_local);
    const from = fromDate.toISOString().slice(0, 16);

    fetch(`/api/data?from=${from}&to=${to}&format=json`)
        .then(res => res.json())
        .then(data => {
            const labels = data.map(m => m.timestamp.slice(11, 16));

            // Запазваме оригиналните стойности в Wh
            const original_pps = data.map(m => m.pps_power);
            const original_consumption = data.map(m => m.self_consumption);
            const original_exporting = data.map(m => m.exporting);
            const original_importing = data.map(m => m.importing);

            const ctx = document.getElementById("chart").getContext("2d");

            const chart = new Chart(ctx, {
                type: "line",
                data: {
                    labels: labels,
                    datasets: []
                },
                options: {
                    responsive: true,
                    plugins: {
                        legend: { position: 'top' }
                    },
                    scales: {
                        x: {
                            title: { display: true, text: "Час" }
                        },
                        y: {
                            beginAtZero: true,
                            title: {
                                display: true,
                                text: "W" // ще се обнови динамично
                            }
                        }
                    }
                }
            });

            // Функция за обновяване на графиката според избрани опции и единица
            window.updateChart = function () {
                const unitFactor = parseFloat(document.getElementById("unitSelector").value); // 1, 0.001, 0.000001
                const unitLabel = getUnitLabel().slice(0, -1); // "W", "kW", "MW"
                const conversionFactor = 3600 / modbus_refresh_seconds; // от Wh към W

                chart.data.datasets = []; // изчистване

                if (document.getElementById("show_pps").checked) {
                    chart.data.datasets.push({
                        label: "Производство (" + unitLabel + ")",
                        data: original_pps.map(v => v * conversionFactor * unitFactor),
                        borderWidth: 2,
                        fill: false,
                        tension: 0.1
                    });
                }

                if (document.getElementById("show_consumption").checked) {
                    chart.data.datasets.push({
                        label: "Потребление (" + unitLabel + ")",
                        data: original_consumption.map(v => v * conversionFactor * unitFactor),
                        borderWidth: 2,
                        fill: false,
                        tension: 0.1
                    });
                }

                if (document.getElementById("show_export").checked) {
                    chart.data.datasets.push({
                        label: "Износ (" + unitLabel + ")",
                        data: original_exporting.map(v => v * conversionFactor * unitFactor),
                        borderWidth: 2,
                        fill: false,
                        tension: 0.1
                    });
                }

                if (document.getElementById("show_import").checked) {
                    chart.data.datasets.push({
                        label: "Внос (" + unitLabel + ")",
                        data: original_importing.map(v => v * conversionFactor * unitFactor),
                        borderWidth: 2,
                        fill: false,
                        tension: 0.1
                    });
                }

                // Обновяване на заглавието на оста Y
                chart.options.scales.y.title.text = unitLabel;

                chart.update();
            };

            // Свързване на чекбоксовете с updateChart()
            ["show_pps", "show_consumption", "show_export", "show_import"].forEach(id => {
                document.getElementById(id).addEventListener("change", updateChart);
            });

            // Свързване на селектора за мерна единица
            document.getElementById("unitSelector").addEventListener("change", updateChart);

            updateChart(); // първоначално зареждане
        });
}


document.addEventListener("DOMContentLoaded", function () {
    const unitSelect = document.getElementById("unitSelector");
    if (unitSelect) {
        unitSelect.addEventListener("change", function () {
            if (currentData.length > 0) {
                renderSummary(currentData);
                renderMeasurementTable(currentData);
            }
            loadCurrent();
            loadTotals();
        });
    }

    // Последователно изпълнение чрез промиси
    loadSettings().then(function () {
        loadCurrent();
        loadTotals();
        loadChart();
    }).catch(function (err) {
        console.error("Грешка при инициализацията:", err);
    });
});




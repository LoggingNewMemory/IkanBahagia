// ==========================================
//              THEME TOGGLE
// ==========================================
const themeToggleBtn = document.getElementById('theme-toggle');
const themeIcon = document.getElementById('theme-icon');
const body = document.body;

if (localStorage.getItem('theme') === 'dark') {
    body.classList.replace('light-theme', 'dark-theme');
    themeIcon.className = 'ph-duotone ph-sun';
}

themeToggleBtn.addEventListener('click', () => {
    if (body.classList.contains('light-theme')) {
        body.classList.replace('light-theme', 'dark-theme');
        themeIcon.className = 'ph-duotone ph-sun';
        localStorage.setItem('theme', 'dark');
    } else {
        body.classList.replace('dark-theme', 'light-theme');
        themeIcon.className = 'ph-duotone ph-moon';
        localStorage.setItem('theme', 'light');
    }
});

// ==========================================
//              FIREBASE SETUP
// ==========================================
const firebaseConfig = {
    databaseURL: "https://aquaclear-36b3f-default-rtdb.asia-southeast1.firebasedatabase.app",
    projectId: "aquaclear-36b3f"
};

firebase.initializeApp(firebaseConfig);
const db = firebase.database();

// --- UI Elements ---
const dotFirebase = document.getElementById('dot-firebase');
const textFirebase = document.getElementById('text-firebase');
const dotArduino = document.getElementById('dot-arduino');
const textArduino = document.getElementById('text-arduino');
const valSuhu = document.getElementById('val-suhu'); 
const valTerakhir = document.getElementById('val-terakhir');
const logList = document.getElementById('log-list');
const scheduleContainer = document.getElementById('schedule-container');
const btnAddJadwal = document.getElementById('btn-add-jadwal');
const btnClearLogs = document.getElementById('btn-clear-logs');
const btnResetWifi = document.getElementById('btn-reset-wifi'); // Kobo daftarin id tombolnya di sini

// --- Path Firebase ---
const sensorRef = db.ref("Sensor");
const jadwalRef = db.ref("Pakan_ikan/Jadwal");
const statusRef = db.ref("Pakan_ikan/Status");
const logsRef = db.ref("Pakan_ikan/Logs");

// ==========================================
//           FIREBASE LISTENERS
// ==========================================

let arduinoTimeout;

// 1. Connection Status
db.ref(".info/connected").on("value", (snap) => {
    if (snap.val() === true) {
        dotFirebase.className = "dot green";
        textFirebase.textContent = "Connected";
    } else {
        dotFirebase.className = "dot red";
        textFirebase.textContent = "Disconnected";
    }
});

// 2. Sensor & Heartbeat
sensorRef.on("value", (snapshot) => {
    const data = snapshot.val();
    if (data) {
        if (data.suhu !== undefined) valSuhu.textContent = data.suhu + " °C";
        dotArduino.className = "dot green";
        textArduino.textContent = "Data Synced";
        clearTimeout(arduinoTimeout);
        arduinoTimeout = setTimeout(() => {
            dotArduino.className = "dot red";
            textArduino.textContent = "Disconnected";
        }, 15000); 
    }
});

// 3. Status Terakhir Makan
statusRef.on("value", (snapshot) => {
    const data = snapshot.val();
    if (data && data.Terakhir_makan) valTerakhir.textContent = data.Terakhir_makan;
});

// 4. Logs
logsRef.limitToLast(15).on("value", (snapshot) => {
    logList.innerHTML = ""; 
    if (!snapshot.exists()) {
        logList.innerHTML = '<li class="empty-state"><i class="ph-duotone ph-list-dashes"></i><p>Belum ada riwayat pakan.</p></li>';
        return;
    }
    const logsArray = [];
    snapshot.forEach((child) => { logsArray.push(child.val()); });
    logsArray.reverse().forEach((logText) => {
        const li = document.createElement('li');
        li.className = 'log-item';
        li.textContent = logText;
        logList.appendChild(li);
    });
});

// ==========================================
//    LOGIKA DINAMIS JADWAL (ADD/DELETE)
// ==========================================

let countdownInterval;
let currentNextTimeStr = null;

function updateCountdown() {
    const countdownEl = document.getElementById('next-feeding-countdown');
    if (!currentNextTimeStr || !countdownEl) return;

    const now = new Date();
    const [targetHrs, targetMins] = currentNextTimeStr.split(':').map(Number);
    
    let targetDate = new Date(now);
    targetDate.setHours(targetHrs, targetMins, 0, 0);

    // If the exact target time has already passed today, it means next feeding is tomorrow
    if (targetDate <= now) {
        targetDate.setDate(targetDate.getDate() + 1);
    }

    const diffMs = targetDate - now;
    if (diffMs <= 0) {
        countdownEl.textContent = "00:00:00";
        return;
    }

    const hours = Math.floor(diffMs / (1000 * 60 * 60));
    const minutes = Math.floor((diffMs % (1000 * 60 * 60)) / (1000 * 60));
    const seconds = Math.floor((diffMs % (1000 * 60)) / 1000);

    countdownEl.textContent = `${String(hours).padStart(2, '0')}:${String(minutes).padStart(2, '0')}:${String(seconds).padStart(2, '0')}`;
}

// Helper to compute next feeding
function updateNextFeedingBanner(scheduleItems) {
    const nextFeedingEl = document.getElementById('next-feeding-time');
    const banner = document.getElementById('next-feeding-banner');
    
    if(!scheduleItems || scheduleItems.length === 0) {
        if(nextFeedingEl) nextFeedingEl.textContent = '--:--';
        if(banner) banner.style.display = 'none';
        currentNextTimeStr = null;
        return;
    }
    
    if(banner) banner.style.display = 'flex';
    
    const now = new Date();
    const currentHrs = String(now.getHours()).padStart(2, '0');
    const currentMins = String(now.getMinutes()).padStart(2, '0');
    const currentTimeStr = `${currentHrs}:${currentMins}`;
    
    // Sort times chronologically to find the upcoming one
    const times = scheduleItems.map(item => item.time).sort((a,b) => a.localeCompare(b));
    
    // Strictly greater than to prevent countdown showing 00:00:00 during the feeding minute
    let nextTime = times.find(t => t > currentTimeStr);
    if (!nextTime) {
        nextTime = times[0]; // wraps around to next day
    }
    
    if(nextFeedingEl) nextFeedingEl.textContent = nextTime;
    currentNextTimeStr = nextTime;
    
    updateCountdown();
    if (!countdownInterval) {
        countdownInterval = setInterval(updateCountdown, 1000);
    }
}

// Fungsi buat render ulang semua jadwal dari Firebase
jadwalRef.on("value", (snapshot) => {
    scheduleContainer.innerHTML = "";
    const data = snapshot.val();
    
    if (!data) {
        scheduleContainer.innerHTML = '<div class="empty-state"><i class="ph-duotone ph-calendar-plus"></i><p>Klik Tambah untuk buat jadwal!</p></div>';
        updateNextFeedingBanner([]);
        return;
    }

    const keys = Object.keys(data);
    const count = keys.length;

    // Sort schedules by newest added first (ID descending)
    const scheduleItems = keys.map(key => ({ id: key, time: data[key] }));
    scheduleItems.sort((a, b) => b.id.localeCompare(a.id));

    updateNextFeedingBanner(scheduleItems);

    scheduleItems.forEach((item, index) => {
        const row = document.createElement('div');
        row.className = `schedule-card ${index === 0 ? 'newest' : ''}`;
        row.innerHTML = `
            <div class="time-display">
                <i class="ph-duotone ph-clock"></i>
                <input type="text" id="input-${item.id}" class="time-input flatpickr-input" value="${item.time}" readonly>
            </div>
            <div class="schedule-actions">
                <button class="btn-delete" data-id="${item.id}" style="${count <= 1 ? 'display:none;' : ''}" title="Delete Schedule"><i class="ph-duotone ph-trash"></i></button>
            </div>
        `;
        scheduleContainer.appendChild(row);

        // Aktifin Flatpickr buat inputan baru ini (Auto-save onChange)
        flatpickr(`#input-${item.id}`, {
            enableTime: true,
            noCalendar: true,
            dateFormat: "H:i",
            time_24hr: true,
            disableMobile: true,
            onChange: function(selectedDates, dateStr, instance) {
                if (dateStr !== item.time) {
                    jadwalRef.child(item.id).set(dateStr)
                        .then(() => showToast("Jadwal diperbarui!", "success"))
                        .catch(e => showToast("Error: " + e, "error"));
                }
            }
        });
    });

    // Pasang event listener ke tombol delete
    document.querySelectorAll('.btn-delete').forEach(btn => {
        btn.onclick = () => {
            const id = btn.getAttribute('data-id');
            // Menghapus tanpa konfirmasi popup agar lebih mudah dan cepat
            jadwalRef.child(id).remove()
                .then(() => showToast("Jadwal dihapus", "info"))
                .catch(e => showToast("Error: " + e, "error"));
        };
    });
});

// ==========================================
//    MODAL ADD SCHEDULE (INTERACTIVE CLOCK)
// ==========================================
const modalAdd = document.getElementById('modal-add-schedule');
const btnCancelModal = document.getElementById('btn-cancel-modal');
const btnSaveModal = document.getElementById('btn-save-modal');
const inputHour = document.getElementById('input-hour');
const inputMinute = document.getElementById('input-minute');
const clockEl = document.querySelector('.analog-clock');
const hourHand = document.getElementById('hour-hand');
const minuteHand = document.getElementById('minute-hand');

let activeInput = inputHour;

inputHour.addEventListener('focus', () => {
    activeInput = inputHour;
    inputHour.classList.add('active');
    inputMinute.classList.remove('active');
});
inputMinute.addEventListener('focus', () => {
    activeInput = inputMinute;
    inputMinute.classList.add('active');
    inputHour.classList.remove('active');
});
inputHour.addEventListener('click', () => inputHour.focus());
inputMinute.addEventListener('click', () => inputMinute.focus());

function getCombinedTime() {
    return `${String(inputHour.value).padStart(2,'0')}:${String(inputMinute.value).padStart(2,'0')}`;
}

let currentHourRotation = 0;
let currentMinuteRotation = 0;

function updateAnalogClock() {
    let hours = parseInt(inputHour.value) || 0;
    let minutes = parseInt(inputMinute.value) || 0;
    
    let targetHourAngle = ((hours % 12) + (minutes / 60)) * 30;
    let targetMinuteAngle = minutes * 6;
    
    // Smooth continuous rotation for Hour Hand
    let hourDiff = targetHourAngle - (currentHourRotation % 360);
    // Handle JS negative modulo behavior
    if (hourDiff < -180) hourDiff += 360;
    else if (hourDiff > 180) hourDiff -= 360;
    
    // Fix for JS modulo on negative numbers: e.g. -30 % 360 is -30. 
    // If target is 330, diff = 330 - (-30) = 360. 
    if (Math.abs(hourDiff) === 360) hourDiff = 0; 
    
    currentHourRotation += hourDiff;
    
    // Smooth continuous rotation for Minute Hand
    let minuteDiff = targetMinuteAngle - (currentMinuteRotation % 360);
    if (minuteDiff < -180) minuteDiff += 360;
    else if (minuteDiff > 180) minuteDiff -= 360;
    
    if (Math.abs(minuteDiff) === 360) minuteDiff = 0;
    
    currentMinuteRotation += minuteDiff;
    
    hourHand.style.transform = `translateX(-50%) rotate(${currentHourRotation}deg)`;
    minuteHand.style.transform = `translateX(-50%) rotate(${currentMinuteRotation}deg)`;
}

inputHour.addEventListener('input', () => {
    let val = parseInt(inputHour.value);
    if(val > 23) inputHour.value = 23;
    if(val < 0) inputHour.value = 0;
    updateAnalogClock();
});
inputMinute.addEventListener('input', () => {
    let val = parseInt(inputMinute.value);
    if(val > 59) inputMinute.value = 59;
    if(val < 0) inputMinute.value = 0;
    updateAnalogClock();
});

// Interactive Dragging
let isDraggingClock = false;
let previousAngle = null;
let currentHourOffset = 0; // 0 or 12

function handleClockDrag(e) {
    if(!isDraggingClock) return;
    if(e.cancelable) e.preventDefault();
    
    const rect = clockEl.getBoundingClientRect();
    const centerX = rect.left + rect.width / 2;
    const centerY = rect.top + rect.height / 2;
    
    let clientX = e.clientX;
    let clientY = e.clientY;
    if(e.touches && e.touches.length > 0) {
        clientX = e.touches[0].clientX;
        clientY = e.touches[0].clientY;
    }
    
    let angle = Math.atan2(clientY - centerY, clientX - centerX) * 180 / Math.PI;
    angle += 90;
    if (angle < 0) angle += 360;
    
    if (activeInput === inputHour) {
        if (previousAngle !== null) {
            let diff = angle - previousAngle;
            // Cross 12 clockwise
            if (diff < -180) {
                currentHourOffset = currentHourOffset === 0 ? 12 : 0;
            }
            // Cross 12 counter-clockwise
            else if (diff > 180) {
                currentHourOffset = currentHourOffset === 0 ? 12 : 0;
            }
        }
        previousAngle = angle;
        
        let hrs = Math.round(angle / 30);
        if (hrs === 12) hrs = 0;
        
        let newHrs = hrs + currentHourOffset;
        inputHour.value = String(newHrs).padStart(2, '0');
    } else {
        let hourIncrement = 0;
        if (previousAngle !== null) {
            let diff = angle - previousAngle;
            if (diff < -180) {
                // Clockwise crossing 0
                hourIncrement = 1;
            } else if (diff > 180) {
                // Counter-clockwise crossing 0
                hourIncrement = -1;
            }
        }
        previousAngle = angle;

        let mins = Math.round(angle / 6);
        if (mins === 60) mins = 0;
        inputMinute.value = String(mins).padStart(2, '0');

        if (hourIncrement !== 0) {
            let currentHrs = parseInt(inputHour.value) || 0;
            let newHrs = currentHrs + hourIncrement;
            if (newHrs > 23) newHrs -= 24;
            if (newHrs < 0) newHrs += 24;
            inputHour.value = String(newHrs).padStart(2, '0');
            currentHourOffset = newHrs >= 12 ? 12 : 0;
        }
    }
    updateAnalogClock();
}

function startClockDrag(e) {
    isDraggingClock = true;
    previousAngle = null;
    let currentHrs = parseInt(inputHour.value) || 0;
    currentHourOffset = currentHrs >= 12 ? 12 : 0;
    handleClockDrag(e);
}

clockEl.addEventListener('mousedown', startClockDrag);
document.addEventListener('mouseup', () => {
    if(isDraggingClock) {
        isDraggingClock = false;
        if(activeInput === inputHour) inputMinute.focus();
    }
});
document.addEventListener('mousemove', handleClockDrag);

clockEl.addEventListener('touchstart', startClockDrag, {passive: false});
document.addEventListener('touchend', () => {
    if(isDraggingClock) {
        isDraggingClock = false;
        if(activeInput === inputHour) inputMinute.focus();
    }
});
document.addEventListener('touchmove', handleClockDrag, {passive: false});

// Tombol Tambah Jadwal Baru (Buka Modal)
btnAddJadwal.onclick = () => {
    const now = new Date();
    inputHour.value = String(now.getHours()).padStart(2, '0');
    inputMinute.value = String(now.getMinutes()).padStart(2, '0');
    
    updateAnalogClock();
    inputHour.focus();
    modalAdd.classList.add('show');
};

btnCancelModal.onclick = () => {
    modalAdd.classList.remove('show');
};

btnSaveModal.onclick = () => {
    const timeToSave = getCombinedTime();
    
    jadwalRef.push(timeToSave)
        .then(() => {
            showToast("Jadwal baru ditambahkan", "success");
            modalAdd.classList.remove('show');
        })
        .catch(e => showToast("Gagal nambah jadwal: " + e, "error"));
};

// Tombol Clear Logs
btnClearLogs.onclick = () => {
    if (confirm("Yakin ingin menghapus semua riwayat pakan?")) {
        logsRef.remove()
            .then(() => showToast("Logs berhasil dihapus!", "success"))
            .catch(e => showToast("Gagal menghapus logs: " + e, "error"));
    }
};

// ==========================================
//    FUNGSI RESET WIFI DARI KOBO
// ==========================================

btnResetWifi.addEventListener('click', () => {
    // Kasih pop-up biar nggak bahaya kalau kepencet
    const konfirmasi = confirm("YABAI! 🚨 Sensei yakin mau reset memori WiFi ESP8266? Nanti dia bakal restart dan masuk mode Access Point (AquaClear_AP) lho!");
    
    if (konfirmasi) {
        // Tembak nilai true ke Firebase
        db.ref("Pakan_ikan/Reset_WiFi").set(true)
            .then(() => showToast("Mantap! Perintah reset berhasil dikirim!", "success"))
            .catch((error) => showToast("Waduh, gagal ngirim perintah Bang: " + error, "error"));
    }
});

// ==========================================
//              TOAST SYSTEM
// ==========================================
function showToast(message, type = 'info') {
    let container = document.getElementById('toast-container');
    if (!container) {
        container = document.createElement('div');
        container.id = 'toast-container';
        container.className = 'toast-container';
        document.body.appendChild(container);
    }
    
    const toast = document.createElement('div');
    toast.className = `toast ${type}`;
    
    let icon = 'ph-info';
    if(type === 'success') icon = 'ph-check-circle';
    if(type === 'error') icon = 'ph-warning-circle';
    
    toast.innerHTML = `<i class="ph-duotone ${icon}"></i><span>${message}</span>`;
    container.appendChild(toast);
    
    // Trigger animation
    setTimeout(() => toast.classList.add('show'), 10);
    
    // Auto remove
    setTimeout(() => {
        toast.classList.remove('show');
        setTimeout(() => toast.remove(), 300);
    }, 3000);
}
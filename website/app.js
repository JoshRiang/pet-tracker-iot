(() => {
  "use strict";

  const config = window.PET_TRACKER_CONFIG || {};
  const STORAGE_KEY = "whereismydoggie.apiBase";
  const POLL_MS = Number(config.pollMs) || 3000;

  const state = {
    apiBase: normalizeBase(localStorage.getItem(STORAGE_KEY) || config.apiBase || ""),
    pets: [],
    gateway: null,
    online: false,
    loading: false,
    lastError: "",
  };

  const map = L.map("map", {
    zoomControl: true,
    attributionControl: true,
  }).setView([-6.2, 106.816], 11);

  L.tileLayer("https://{s}.tile.openstreetmap.org/{z}/{x}/{y}.png", {
    maxZoom: 19,
    attribution: '&copy; <a href="https://www.openstreetmap.org/copyright">OpenStreetMap</a>',
  }).addTo(map);

  const markers = new Map();
  const connectionPill = document.getElementById("connection-pill");
  const connectionLabel = document.getElementById("connection-label");
  const petList = document.getElementById("pet-list");
  const mapEmpty = document.getElementById("map-empty");
  const mapCount = document.getElementById("map-count");
  const mapMeta = document.getElementById("map-meta");
  const petCount = document.getElementById("pet-count");
  const gatewayState = document.getElementById("gateway-state");
  const settingsDialog = document.getElementById("settings-dialog");
  const apiInput = document.getElementById("api-input");
  const settingsNote = document.getElementById("settings-note");

  document.getElementById("settings-button").addEventListener("click", openSettings);
  document.getElementById("save-button").addEventListener("click", saveSettings);
  document.getElementById("reset-button").addEventListener("click", resetSettings);

  petList.addEventListener("click", (event) => {
    const button = event.target.closest("[data-command]");
    if (!button || button.disabled) return;
    sendCommand(button.dataset.target, button.dataset.command, button);
  });

  document.addEventListener("visibilitychange", () => {
    if (!document.hidden) refresh();
  });

  function normalizeBase(value) {
    return String(value || "").trim().replace(/\/+$/, "");
  }

  function setConnection(mode, label) {
    connectionPill.classList.remove("status-online", "status-offline", "status-neutral");
    connectionPill.classList.add(`status-${mode}`);
    connectionLabel.textContent = label;
  }

  function openSettings() {
    apiInput.value = state.apiBase;
    settingsNote.textContent = "";
    settingsDialog.showModal();
  }

  function saveSettings(event) {
    event.preventDefault();
    const value = normalizeBase(apiInput.value);
    if (!value) {
      settingsNote.textContent = "Enter a gateway URL first.";
      return;
    }
    try {
      new URL(value);
    } catch {
      settingsNote.textContent = "That does not look like a valid URL.";
      return;
    }
    state.apiBase = value;
    localStorage.setItem(STORAGE_KEY, value);
    settingsDialog.close();
    refresh();
  }

  function resetSettings() {
    const value = normalizeBase(config.apiBase || "");
    state.apiBase = value;
    localStorage.removeItem(STORAGE_KEY);
    apiInput.value = value;
    settingsNote.textContent = "Using the default address.";
  }

  async function refresh() {
    if (state.loading) return;
    if (!state.apiBase) {
      state.online = false;
      render();
      return;
    }

    state.loading = true;
    const controller = new AbortController();
    const timer = setTimeout(() => controller.abort(), 4500);

    try {
      const response = await fetch(`${state.apiBase}/api/pets`, {
        signal: controller.signal,
        headers: { Accept: "application/json" },
        cache: "no-store",
      });
      if (!response.ok) throw new Error(`HTTP ${response.status}`);
      const data = await response.json();
      state.gateway = data;
      state.pets = Array.isArray(data.pets) ? data.pets : [];
      state.online = true;
      state.lastError = "";
    } catch (error) {
      state.online = false;
      state.lastError = error.name === "AbortError" ? "Gateway timed out" : error.message;
    } finally {
      clearTimeout(timer);
      state.loading = false;
      render();
    }
  }

  function render() {
    if (state.online) {
      setConnection("online", "Gateway online");
      gatewayState.textContent = state.gateway && state.gateway.wifi ? "Online" : "Wi-Fi down";
    } else {
      setConnection("offline", "Gateway offline");
      gatewayState.textContent = "Offline";
    }

    renderPets();
    renderMap();
  }

  function renderPets() {
    petList.replaceChildren();

    if (!state.pets.length) {
      const empty = document.createElement("div");
      empty.className = "empty-state";
      empty.innerHTML =
        '<p class="empty-title">No collars yet</p>' +
        '<p class="empty-copy">Power a collar and wait for its first 433 MHz packet.</p>';
      petList.append(empty);
      return;
    }

    for (const pet of state.pets) {
      petList.append(buildPetCard(pet));
    }
  }

  function buildPetCard(pet) {
    const card = document.createElement("article");
    card.className = "pet-row";

    const top = document.createElement("div");
    top.className = "pet-row-top";

    const identity = document.createElement("div");
    identity.className = "pet-identity";

    const avatar = document.createElement("div");
    avatar.className = "pet-avatar";
    avatar.textContent = String(pet.id || "?").slice(0, 2).toUpperCase();

    const names = document.createElement("div");
    const name = document.createElement("p");
    name.className = "pet-name";
    name.textContent = pet.id || "Unknown collar";
    const sub = document.createElement("p");
    sub.className = "pet-sub";
    sub.textContent = pet.hop > 0 ? `Via ${pet.hop} relay${pet.hop > 1 ? "s" : ""}` : "Direct link";
    names.append(name, sub);
    identity.append(avatar, names);

    const badge = document.createElement("span");
    const status = pet.stale ? "stale" : pet.fix ? "live" : "nofix";
    badge.className = `state-badge state-${status}`;
    badge.textContent = pet.stale ? "Stale" : pet.fix ? "Live" : "No fix";

    top.append(identity, badge);

    const metrics = document.createElement("div");
    metrics.className = "pet-metrics";
    metrics.append(
      metric("Battery", Number.isFinite(pet.battery) ? `${pet.battery}%` : "n/a"),
      metric("Satellites", Number.isFinite(pet.sat) ? String(pet.sat) : "n/a"),
      metric("Updated", formatAge(pet.age_ms))
    );

    const footer = document.createElement("div");
    footer.className = "pet-row-foot";

    const coords = document.createElement("span");
    coords.className = "pet-coords";
    coords.textContent = pet.fix
      ? `${Number(pet.lat).toFixed(5)}, ${Number(pet.lng).toFixed(5)}`
      : "Waiting for GPS fix";

    const find = document.createElement("button");
    find.type = "button";
    find.className = "button button-find";
    find.textContent = "Find";
    find.dataset.command = "FIND";
    find.dataset.target = pet.id || "ALL";
    find.disabled = !state.online;

    footer.append(coords, find);
    card.append(top, metrics, footer);
    return card;
  }

  function metric(label, value) {
    const box = document.createElement("div");
    const key = document.createElement("span");
    key.className = "metric-label";
    key.textContent = label;
    const val = document.createElement("span");
    val.className = "metric-value";
    val.textContent = value;
    box.append(key, val);
    return box;
  }

  function renderMap() {
    const visible = state.pets.filter((pet) => pet.fix && Number.isFinite(Number(pet.lat)) && Number.isFinite(Number(pet.lng)));

    mapCount.textContent = String(visible.length);
    petCount.textContent = String(state.pets.length);

    const ages = state.pets
      .map((pet) => Number(pet.age_ms))
      .filter((age) => Number.isFinite(age));
    mapMeta.textContent = ages.length
      ? `Last packet ${formatAge(Math.min(...ages))}`
      : "No packets yet";

    mapEmpty.hidden = visible.length > 0;

    const seen = new Set();
    for (const pet of visible) {
      const id = pet.id || "?";
      seen.add(id);
      const lat = Number(pet.lat);
      const lng = Number(pet.lng);
      const status = pet.stale ? "stale" : "live";
      const icon = L.divIcon({
        className: "",
        html: `<div class="pet-marker ${status}">${escapeHtml(String(id).slice(0, 2).toUpperCase())}</div>`,
        iconSize: [28, 28],
        iconAnchor: [14, 14],
      });

      if (markers.has(id)) {
        markers.get(id).setLatLng([lat, lng]).setIcon(icon);
      } else {
        markers.set(id, L.marker([lat, lng], { icon }).addTo(map));
      }
    }

    for (const [id, marker] of markers) {
      if (!seen.has(id)) {
        marker.remove();
        markers.delete(id);
      }
    }

    if (visible.length) {
      const bounds = L.latLngBounds(visible.map((pet) => [Number(pet.lat), Number(pet.lng)]));
      map.fitBounds(bounds.pad(0.35), { maxZoom: 16, animate: true });
    }
  }

  async function sendCommand(target, command, button) {
    if (!state.online) return;
    const original = button.textContent;
    button.disabled = true;
    button.textContent = "Sending…";

    try {
      const response = await fetch(`${state.apiBase}/api/command`, {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ target, action: command, n: 5 }),
      });
      if (!response.ok) throw new Error(`HTTP ${response.status}`);
      button.textContent = "Sent";
      setTimeout(() => {
        button.textContent = original;
        button.disabled = false;
      }, 1400);
    } catch (error) {
      button.textContent = "Failed";
      setTimeout(() => {
        button.textContent = original;
        button.disabled = false;
      }, 1600);
      state.lastError = error.message;
      setConnection("offline", "Command failed");
    }
  }

  function formatAge(ms) {
    if (!Number.isFinite(Number(ms))) return "n/a";
    const seconds = Math.max(0, Math.round(Number(ms) / 1000));
    if (seconds < 60) return `${seconds}s ago`;
    const minutes = Math.round(seconds / 60);
    return `${minutes}m ago`;
  }

  function escapeHtml(value) {
    return value.replace(/[&<>"']/g, (char) => ({
      "&": "&amp;",
      "<": "&lt;",
      ">": "&gt;",
      '"': "&quot;",
      "'": "&#039;",
    }[char]));
  }

  render();
  refresh();
  setInterval(() => {
    if (!document.hidden) refresh();
  }, POLL_MS);
})();

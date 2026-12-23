'use strict';

const state = {
  view: 'calendar',
  settings: null,
  signs: [],
  events: [],
  calendarDate: new Date(),
  selectedDate: localDateString(new Date()),
  citySuggestions: [],
  citySearchQuery: '',
  recommendation: null,
  lastRecommendationRequest: null,
  forecast: null,
  weatherCity: '',
  horoscope: null,
  recommendationError: '',
  weatherError: '',
  horoscopeError: '',
  forecastDays: 7,
  activityProfiles: null,
  activityProfilesLoading: false,
  activityProfilesError: '',
  criteriaCatalog: []
};

const app = document.getElementById('app');
const toastElement = document.getElementById('toast');
const eventDialog = document.getElementById('event-dialog');
const eventForm = document.getElementById('event-form');
const activityDialog = document.getElementById('activity-dialog');
const activityForm = document.getElementById('activity-form');
let toastTimer = null;

const VIEW_META = {
  calendar: { title: 'Календарь', eyebrow: 'ВАШЕ ЛИЧНОЕ ПРОСТРАНСТВО' },
  recommendations: { title: 'Подбор даты', eyebrow: 'ПЛАНИРУЙТЕ С УЧЁТОМ ПОГОДЫ' },
  weather: { title: 'Погода', eyebrow: 'ПОГОДА ДЛЯ ВАШИХ ПЛАНОВ' },
  horoscope: { title: 'Гороскоп', eyebrow: 'ЕЖЕДНЕВНЫЙ ГОРОСКОП' },
  settings: { title: 'Настройки', eyebrow: 'ВАШ ПРОФИЛЬ И ПРЕДПОЧТЕНИЯ' }
};

const ACTIVITY_FALLBACKS = [
  { id: 'picnic', name: 'Пикник', description: 'Тёплая погода, умеренный ветер и небольшая вероятность осадков.' },
  { id: 'walk', name: 'Прогулка', description: 'Комфортная температура и условия для прогулки.' },
  { id: 'cycling', name: 'Велосипед', description: 'Подходящие температура, ветер и количество осадков.' },
  { id: 'running', name: 'Пробежка', description: 'Умеренная температура, ветер и осадки.' },
  { id: 'outdoor_meeting', name: 'Встреча на открытом воздухе', description: 'Комфортные условия для встречи вне помещения.' }
];

const WEEKDAYS = [
  ['monday', 'Понедельник'], ['tuesday', 'Вторник'], ['wednesday', 'Среда'],
  ['thursday', 'Четверг'], ['friday', 'Пятница'], ['saturday', 'Суббота'], ['sunday', 'Воскресенье']
];


const ACTIVITY_CRITERIA = [
  {
    id: 'temperature', name: 'Температура', unit: '°C',
    help: 'Комфортный диапазон и жёсткие минимальная и максимальная температуры.',
    fields: [
      ['comfortMin', 'Комфортный минимум', 15, -80, 65], ['comfortMax', 'Комфортный максимум', 25, -80, 65],
      ['hardMin', 'Жёсткий минимум', 5, -80, 65], ['hardMax', 'Жёсткий максимум', 35, -80, 65]
    ]
  },
  {
    id: 'precipitation', name: 'Осадки', unit: 'мм / %',
    help: 'Подробный прогноз использует вероятность осадков; дальние горизонты — количество в мм; ERA5 — историческую частоту влажных дней.',
    fields: [
      ['detailedForecastLimit', 'Вероятность для прогноза, %', 60, 0, 100],
      ['longRangeLimit', 'Количество для дальних горизонтов, мм', 5, 0, 1000],
      ['historicalWetDayFrequencyLimitPercent', 'Порог исторической частоты, %', 100, 0, 100]
    ]
  },
  {
    id: 'wind', name: 'Ветер', unit: 'км/ч',
    help: 'Комфортная максимальная и предельно допустимая скорость ветра.',
    fields: [['comfortMax', 'Комфортный максимум', 15, 0, 500], ['hardMax', 'Жёсткий максимум', 40, 0, 500]]
  },
  {
    id: 'cloud_cover', name: 'Облачность', unit: '%',
    help: 'Подробный прогноз и ERA5: средняя облачность от местного заката до следующего восхода. Seasonal: приблизительный срез около 18:00. CMIP6: доступна только среднесуточная облачность, она не используется как ночная оценка.',
    fields: [['comfortMax', 'Комфортный максимум', 25, 0, 100], ['hardMax', 'Жёсткий максимум', 85, 0, 100]]
  }
];

const ACTIVITY_CRITERION_NAMES = {
  temperature: 'Температура', precipitation: 'Осадки', wind: 'Ветер', cloud_cover: 'Облачность'
};

function ensureActivityProfilesLoaded() {
  if (state.activityProfiles !== null || state.activityProfilesLoading) return;
  void refreshActivityProfiles(true);
}

async function refreshActivityProfiles(renderAfter = true) {
  state.activityProfilesLoading = true;
  state.activityProfilesError = '';
  try {
    const result = await api('/api/activities');
    state.activityProfiles = Array.isArray(result.activities) ? result.activities : [];
    state.criteriaCatalog = Array.isArray(result.criteriaCatalog) ? result.criteriaCatalog : [];
  } catch (error) {
    state.activityProfiles = [];
    state.activityProfilesError = error.message;
  } finally {
    state.activityProfilesLoading = false;
    if (renderAfter && state.view === 'recommendations') renderRecommendationPage();
  }
}

function renderActivityCriteriaEditor() {
  return ACTIVITY_CRITERIA.map(criterion => `
    <section class="criterion-editor" data-criterion-editor="${criterion.id}">
      <div class="criterion-editor-heading">
        <label class="criterion-toggle">
          <input type="checkbox" name="enabled_${criterion.id}">
          <span><strong>${criterion.name}</strong><small>${criterion.unit}</small></span>
        </label>
        <label class="criterion-weight"><span>Вес, %</span><input type="number" name="weight_${criterion.id}" min="0" max="100" step="1" value="0" required></label>
      </div>
      <p class="criterion-help">${criterion.help}</p>
      <div class="criterion-fields">
        ${criterion.fields.map(([field, label, value, min, max]) => `
          <label class="form-field"><span>${label}</span><input type="number" name="${criterion.id}_${field}" min="${min ?? 0}" max="${max ?? 100000}" step="0.1" value="${value}" required></label>
        `).join('')}
      </div>
    </section>
  `).join('');
}

function renderActivityProfilesManagement() {
  if (state.activityProfiles === null || state.activityProfilesLoading) {
    return '<section class="panel activity-management"><div class="panel-kicker">МОИ АКТИВНОСТИ</div><p class="muted">Загружаем сохранённые активности…</p></section>';
  }
  if (state.activityProfilesError) {
    return `<section class="panel activity-management"><div class="panel-heading"><div><div class="panel-kicker">МОИ АКТИВНОСТИ</div><h3>Не удалось загрузить профили</h3></div><button class="button button-secondary" type="button" data-action="retry-activities">Повторить</button></div><p class="muted">${escapeHtml(state.activityProfilesError)}</p></section>`;
  }

  const customProfiles = (state.activityProfiles || []).filter(profile => !profile.builtIn);
  const cards = customProfiles.length ? customProfiles.map(profile => {
    const active = Object.entries(profile.criteria || {})
      .filter(([, criterion]) => criterion.enabled)
      .map(([id, criterion]) => `${ACTIVITY_CRITERION_NAMES[id] || id} ${criterion.weightPercent}%`)
      .join(' · ');
    return `
      <article class="activity-profile-row">
        <div class="activity-profile-copy"><strong>${escapeHtml(profile.name)}</strong><small>${escapeHtml(active || 'Нет активных критериев')}</small></div>
        <div class="activity-profile-actions">
          <button class="button button-secondary button-quiet" type="button" data-action="edit-activity" data-activity-id="${escapeHtml(profile.id)}">Изменить</button>
          <button class="button button-danger button-quiet" type="button" data-action="delete-activity" data-activity-id="${escapeHtml(profile.id)}">Удалить</button>
        </div>
      </article>`;
  }).join('') : '<p class="muted">Пока нет собственных активностей. Создайте профиль из шаблона или с нуля.</p>';

  const planned = (state.criteriaCatalog || []).filter(item => !item.supported);
  const plannedNote = planned.length
    ? `<details class="planned-criteria"><summary>Другие критерии, которые планируется добавить (${planned.length})</summary><p>${planned.map(item => escapeHtml(item.name)).join(' · ')}</p><small>Они появятся после подключения источников данных и проверки расчётов.</small></details>`
    : '';

  return `
    <section class="panel activity-management">
      <div class="panel-heading"><div><div class="panel-kicker">МОИ АКТИВНОСТИ</div><h3>Собственные профили</h3></div><button class="button button-primary" type="button" data-action="create-activity">＋ Добавить</button></div>
      <div class="activity-profile-list">${cards}</div>
      ${plannedNote}
    </section>`;
}

function updateActivityWeightsSummary() {
  if (!activityForm) return;
  const enabled = ACTIVITY_CRITERIA.filter(criterion =>
    activityForm.elements[`enabled_${criterion.id}`]?.checked);
  const total = enabled.reduce((sum, criterion) =>
    sum + Number(activityForm.elements[`weight_${criterion.id}`]?.value || 0), 0);
  const summary = document.getElementById('activity-weight-total');
  if (!summary) return;
  summary.textContent = `Сумма весов: ${formatNumber(total, 0)}%${enabled.length === 0 ? ' · выберите хотя бы один критерий' : total === 100 ? ' · корректно' : ' · должно быть ровно 100%'}`;
  summary.classList.toggle('valid', enabled.length > 0 && Math.abs(total - 100) < 0.001);
}

function applyActivityProfileToForm(profile, keepName = true) {
  if (!profile) return;
  if (!keepName) activityForm.elements.name.value = profile.name || '';
  for (const definition of ACTIVITY_CRITERIA) {
    const criterion = profile.criteria?.[definition.id];
    if (!criterion) continue;
    activityForm.elements[`enabled_${definition.id}`].checked = Boolean(criterion.enabled);
    activityForm.elements[`weight_${definition.id}`].value = criterion.weightPercent ?? 0;
    for (const [field] of definition.fields) {
      activityForm.elements[`${definition.id}_${field}`].value = criterion[field] ?? 0;
    }
  }
  updateActivityWeightsSummary();
}

function openActivityDialog(profile = null) {
  if (!Array.isArray(state.activityProfiles) || state.activityProfiles.length === 0) {
    showToast('Сначала загрузите список активностей.', 'error');
    void refreshActivityProfiles(true);
    return;
  }
  activityForm.reset();
  const idInput = activityForm.elements.activityId;
  const templateField = document.getElementById('activity-template-field');
  const templateSelect = activityForm.elements.template;
  idInput.value = profile?.id || '';
  activityForm.elements.name.value = profile?.name || '';
  document.getElementById('activity-dialog-title').textContent = profile ? 'Изменить активность' : 'Новая активность';
  templateField.hidden = Boolean(profile);
  templateSelect.disabled = Boolean(profile);
  templateSelect.value = '';

  const initial = profile || {
    criteria: {
      temperature: { enabled: false, weightPercent: 0, comfortMin: 15, comfortMax: 25, hardMin: 5, hardMax: 35 },
      precipitation: { enabled: false, weightPercent: 0, detailedForecastLimit: 60, longRangeLimit: 5, historicalWetDayFrequencyLimitPercent: 100 },
      wind: { enabled: false, weightPercent: 0, comfortMax: 15, hardMax: 40 },
      cloud_cover: { enabled: false, weightPercent: 0, comfortMax: 25, hardMax: 85 }
    }
  };
  applyActivityProfileToForm(initial, true);
  activityDialog.showModal();
  activityForm.elements.name.focus();
}

function collectActivityProfile(form) {
  const criteria = {};
  for (const definition of ACTIVITY_CRITERIA) {
    const enabled = form.elements[`enabled_${definition.id}`].checked;
    const criterion = {
      enabled,
      weightPercent: enabled ? Number(form.elements[`weight_${definition.id}`].value) : 0,
      comfortMin: 0,
      comfortMax: 0,
      hardMin: 0,
      hardMax: 0,
      detailedForecastLimit: 0,
      longRangeLimit: 0,
      historicalWetDayFrequencyLimitPercent: 100
    };
    for (const [field] of definition.fields) {
      criterion[field] = Number(form.elements[`${definition.id}_${field}`].value);
    }
    criteria[definition.id] = criterion;
  }
  return { name: form.elements.name.value.trim(), criteria };
}

async function saveActivityProfile(form) {
  const body = collectActivityProfile(form);
  const enabled = ACTIVITY_CRITERIA.filter(item => body.criteria[item.id].enabled);
  const weightTotal = enabled.reduce((sum, item) => sum + body.criteria[item.id].weightPercent, 0);
  if (!body.name) {
    showToast('Введите название активности.', 'error');
    return;
  }
  if (enabled.length === 0) {
    showToast('Выберите хотя бы один погодный критерий.', 'error');
    return;
  }
  if (Math.abs(weightTotal - 100) > 0.001) {
    showToast('Сумма весов включённых критериев должна составлять ровно 100%.', 'error');
    return;
  }

  const id = form.elements.activityId.value;
  const button = form.querySelector('button[type="submit"]');
  button.disabled = true;
  try {
    await api(id ? `/api/activities/${encodeURIComponent(id)}` : '/api/activities', {
      method: id ? 'PUT' : 'POST', body: JSON.stringify(body)
    });
    activityDialog.close();
    await refreshActivityProfiles(false);
    renderRecommendationPage();
    showToast(id ? 'Активность обновлена.' : 'Активность добавлена.');
  } catch (error) {
    showToast(`Не удалось сохранить активность: ${error.message}`, 'error');
  } finally {
    button.disabled = false;
  }
}

async function deleteActivityProfile(id) {
  const profile = state.activityProfiles?.find(item => item.id === id);
  if (!profile) return;
  if (!window.confirm(`Удалить активность «${profile.name}»?`)) return;
  try {
    await api(`/api/activities/${encodeURIComponent(id)}`, { method: 'DELETE' });
    await refreshActivityProfiles(false);
    if (state.lastRecommendationRequest?.activity === id) {
      state.lastRecommendationRequest = null;
      state.recommendation = null;
    }
    renderRecommendationPage();
    showToast('Собственная активность удалена.');
  } catch (error) {
    showToast(`Не удалось удалить активность: ${error.message}`, 'error');
  }
}

function localDateString(date) {
  const year = date.getFullYear();
  const month = String(date.getMonth() + 1).padStart(2, '0');
  const day = String(date.getDate()).padStart(2, '0');
  return `${year}-${month}-${day}`;
}

function parseLocalDate(value) {
  const [year, month, day] = String(value).slice(0, 10).split('-').map(Number);
  return new Date(year, month - 1, day);
}

function addDays(value, amount) {
  const date = parseLocalDate(value);
  date.setDate(date.getDate() + amount);
  return localDateString(date);
}

function addMonths(date, amount) {
  return new Date(date.getFullYear(), date.getMonth() + amount, 1);
}

function escapeHtml(value) {
  return String(value ?? '').replace(/[&<>"']/g, character => ({
    '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;'
  })[character]);
}

function formatDate(value, options = {}) {
  if (!value) return '—';
  return new Intl.DateTimeFormat('ru-RU', options).format(parseLocalDate(value));
}

function formatNumber(value, digits = 1) {
  if (value === null || value === undefined || !Number.isFinite(Number(value))) return '—';
  return new Intl.NumberFormat('ru-RU', { maximumFractionDigits: digits }).format(Number(value));
}

function showToast(message, type = 'success') {
  toastElement.textContent = message;
  toastElement.className = `toast visible${type === 'error' ? ' error' : ''}`;
  window.clearTimeout(toastTimer);
  toastTimer = window.setTimeout(() => toastElement.classList.remove('visible'), 3600);
}

async function api(path, options = {}) {
  let response;
  try {
    response = await fetch(path, {
      ...options,
      headers: {
        ...(options.body ? { 'Content-Type': 'application/json' } : {}),
        ...(options.headers || {})
      }
    });
    setServerStatus(true, 'Сервер работает');
  } catch {
    setServerStatus(false, 'Сервер недоступен');
    throw new Error('Не удалось связаться с сервером DayPick. Проверьте, что сервер запущен, и повторите действие.');
  }

  if (response.status === 204) return null;
  const responseText = await response.text();
  let data = null;
  if (responseText) {
    try {
      data = JSON.parse(responseText);
    } catch {
      throw new Error(`Сервер вернул некорректный ответ (HTTP ${response.status}).`);
    }
  }

  if (!response.ok) {
    const message = data?.error?.message || `Ошибка HTTP ${response.status}`;
    const code = data?.error?.code;
    throw new Error(code ? `${message} (${code})` : message);
  }
  return data;
}

function setServerStatus(online, label) {
  const dot = document.getElementById('server-dot');
  const text = document.getElementById('server-label');
  dot.className = `server-dot ${online ? 'online' : 'offline'}`;
  text.textContent = label;
}

function setView(view) {
  if (!VIEW_META[view]) return;
  state.view = view;
  const meta = VIEW_META[view];
  document.getElementById('page-title').textContent = meta.title;
  document.getElementById('page-eyebrow').textContent = meta.eyebrow;
  document.querySelectorAll('[data-view]').forEach(button => {
    button.classList.toggle('active', button.dataset.view === view);
  });
  renderCurrentView();
}

function renderCurrentView() {
  switch (state.view) {
    case 'calendar': renderCalendar(); break;
    case 'recommendations': renderRecommendationPage(); break;
    case 'weather': renderWeatherPage(); break;
    case 'horoscope': renderHoroscopePage(); break;
    case 'settings': renderSettingsPage(); break;
    default: renderCalendar();
  }
}

function calendarGridDates() {
  const firstOfMonth = new Date(state.calendarDate.getFullYear(), state.calendarDate.getMonth(), 1);
  const mondayOffset = (firstOfMonth.getDay() + 6) % 7;
  const firstCell = new Date(firstOfMonth);
  firstCell.setDate(firstCell.getDate() - mondayOffset);
  return Array.from({ length: 42 }, (_, index) => {
    const date = new Date(firstCell);
    date.setDate(firstCell.getDate() + index);
    return localDateString(date);
  });
}

function eventTouchesDate(event, date) {
  const dayStart = `${date}T00:00`;
  const dayEnd = `${addDays(date, 1)}T00:00`;
  return event.start < dayEnd && event.end > dayStart;
}

async function loadCalendarEvents() {
  const dates = calendarGridDates();
  const from = `${dates[0]}T00:00`;
  const to = `${addDays(dates[dates.length - 1], 1)}T00:00`;
  try {
    state.events = await api(`/api/events?from=${encodeURIComponent(from)}&to=${encodeURIComponent(to)}`);
    return true;
  } catch (error) {
    showToast(error.message, 'error');
    state.events = [];
    return false;
  }
}

function eventsForDate(date) {
  return state.events.filter(event => eventTouchesDate(event, date))
    .sort((first, second) => first.start.localeCompare(second.start));
}

function eventTime(event) {
  if (event.allDay) return 'Весь день';
  return event.start.slice(11, 16);
}

function renderCalendar() {
  const year = state.calendarDate.getFullYear();
  const month = state.calendarDate.getMonth();
  const monthName = new Intl.DateTimeFormat('ru-RU', { month: 'long', year: 'numeric' }).format(state.calendarDate);
  const dates = calendarGridDates();
  const weekdays = ['ПН', 'ВТ', 'СР', 'ЧТ', 'ПТ', 'СБ', 'ВС'];
  const cells = dates.map(date => {
    const parsed = parseLocalDate(date);
    const inMonth = parsed.getMonth() === month;
    const isToday = date === localDateString(new Date());
    const isSelected = date === state.selectedDate;
    const events = eventsForDate(date);
    const chips = events.slice(0, 2).map(event => `
      <button class="event-chip" type="button" data-action="edit-event" data-event-id="${event.id}" style="--event-color:${escapeHtml(event.color)}" title="${escapeHtml(event.title)}">${escapeHtml(event.title)}</button>
    `).join('');
    const more = events.length > 2 ? `<span class="event-more">+${events.length - 2} ещё</span>` : '';
    return `
      <div class="calendar-cell${inMonth ? '' : ' outside-month'}${isToday ? ' today' : ''}${isSelected ? ' selected' : ''}" data-date-cell="${date}">
        <div class="day-cell-top">
          <button type="button" class="day-number" data-action="select-date" data-date="${date}" aria-label="Выбрать ${date}">${parsed.getDate()}</button>
          ${isToday ? '<span class="day-today-label">сегодня</span>' : ''}
        </div>
        <div class="event-chips">${chips}${more}</div>
      </div>`;
  }).join('');

  const selectedEvents = eventsForDate(state.selectedDate);
  const selectedDate = parseLocalDate(state.selectedDate);
  const selectedDateLabel = new Intl.DateTimeFormat('ru-RU', {
    weekday: 'long', day: 'numeric', month: 'long'
  }).format(selectedDate);
  const eventList = selectedEvents.length ? selectedEvents.map(event => `
    <div class="day-event" style="--event-color:${escapeHtml(event.color)}">
      <span class="event-color-bar"></span>
      <div class="day-event-main"><strong>${escapeHtml(event.title)}</strong><small>${eventTime(event)}${event.location ? ` · ${escapeHtml(event.location)}` : ''}</small></div>
      <button class="event-edit-link" type="button" data-action="edit-event" data-event-id="${event.id}">Изменить</button>
    </div>
  `).join('') : `
    <div class="empty-state">
      <span class="empty-state-icon">＋</span>
      <strong>Пока нет событий</strong>
      <p>Добавьте встречу, задачу или личный план на этот день.</p>
    </div>`;

  app.innerHTML = `
    <div class="calendar-toolbar">
      <div class="calendar-month">
        <h2>${escapeHtml(monthName)}</h2>
        <div class="month-arrows">
          <button class="icon-button" type="button" data-action="previous-month" aria-label="Предыдущий месяц">‹</button>
          <button class="icon-button" type="button" data-action="next-month" aria-label="Следующий месяц">›</button>
        </div>
      </div>
      <div class="calendar-toolbar-actions">
        <button class="button button-secondary" type="button" data-action="today">Сегодня</button>
        <button class="button button-primary" type="button" data-action="new-event"><span>＋</span> Новое событие</button>
      </div>
    </div>
    <div class="calendar-layout">
      <section class="panel calendar-panel" aria-label="Календарь на ${year}-${String(month + 1).padStart(2, '0')}">
        <div class="calendar-weekdays">${weekdays.map(day => `<span>${day}</span>`).join('')}</div>
        <div class="calendar-grid">${cells}</div>
      </section>
      <aside class="calendar-side">
        <section class="panel selected-day-panel">
          <div class="panel-heading"><div><div class="panel-kicker">ВЫБРАННЫЙ ДЕНЬ</div><h3 class="selected-date-title">${escapeHtml(selectedDateLabel)}</h3></div><button class="icon-button" type="button" data-action="new-event" aria-label="Добавить событие">＋</button></div>
          <div class="panel-body"><div class="day-events">${eventList}</div></div>
        </section>
        <section class="quick-pick-card">
          <div class="panel-kicker">ЕСТЬ ИДЕЯ ДЛЯ ПЛАНОВ?</div>
          <h3>Найдём день, который подойдёт лучше</h3>
          <p>Сравним погоду и ваши предпочтения, чтобы выбрать удобную дату.</p>
          <button class="button" type="button" data-view="recommendations">Подобрать дату <span>→</span></button>
        </section>
      </aside>
    </div>`;
}

function defaultRecommendationDates() {
  const from = localDateString(new Date());
  return { from, to: addDays(from, 14) };
}

function renderRecommendationPage() {
  ensureActivityProfilesLoaded();
  const profiles = state.activityProfiles?.length
    ? state.activityProfiles
    : ACTIVITY_FALLBACKS.map(item => ({ id: item.id, name: item.name, builtIn: true }));
  const selectedActivity = state.lastRecommendationRequest?.activity || 'picnic';
  const dates = state.lastRecommendationRequest || defaultRecommendationDates();
  const results = state.recommendation ? renderRecommendationResults(state.recommendation) : `
    <div class="panel results-empty">
      <span class="empty-state-icon">✳</span>
      <h3>Здесь появятся подходящие даты</h3>
      <p>Выберите активность и период. DayPick сравнит погодные условия и ваши предпочтения по дням недели.</p>
    </div>`;

  app.innerHTML = `
    <div class="page-intro"><div><h2>Выберите подходящий день</h2><p>DayPick оценит условия для вашей активности и объяснит результат.</p></div></div>
    <div class="form-layout">
      <section class="panel form-card">
        <div class="panel-kicker">НОВЫЙ ПОДБОР</div>
        <h3>Что планируете?</h3>
        <p>Укажите активность и даты, в которые готовы её провести.</p>
        <form id="recommendation-form">
          <label class="form-field"><span>Активность</span><select name="activity" required>${profiles.map(item => `<option value="${escapeHtml(item.id)}" ${item.id === selectedActivity ? 'selected' : ''}>${escapeHtml(item.name)}</option>`).join('')}</select></label>
          <div class="form-grid two-columns">
            <label class="form-field"><span>С</span><input name="from" type="date" required value="${dates.from}"></label>
            <label class="form-field"><span>По</span><input name="to" type="date" required value="${dates.to}"></label>
          </div>
          <label class="form-field"><span>Количество вариантов</span><select name="limit">${[3, 5, 7, 10].map(limit => `<option value="${limit}" ${Number(dates.limit || 5) === limit ? 'selected' : ''}>${limit} дат</option>`).join('')}</select></label>
          <div class="info-note"><span class="note-symbol">ⓘ</span><span>В оценке учитываются выбранные погодные критерии и ваши предпочтения по дням недели. Гороскоп не влияет на числовой балл.</span></div>
          ${state.settings?.zodiacSign ? `<div class="info-note warning" style="margin-top:9px"><span class="note-symbol">☾</span><span>Гороскопы могут быть добавлены к трём лучшим датам. При отсутствии кэша подбор может расходовать до трёх обращений месячного лимита Astrology API.</span></div>` : ''}
          <button class="button button-primary" type="submit" style="width:100%;margin-top:17px">Найти подходящие даты <span>→</span></button>
        </form>
      </section>
      <section class="results-area" id="recommendation-results">${results}</section>
    </div>
    ${renderActivityProfilesManagement()}`;
}

function renderRecommendationResults(result) {
  const periodWarning = result.hasDatesMeetingHardLimits === false
    ? `<div class="result-summary negative"><strong>В этом периоде нет дат, прошедших критические погодные ограничения</strong><p>Ниже показаны наименее неблагоприятные варианты. Не следует считать их полностью подходящими для выбранной активности.</p></div>`
    : result.hasDatesMeetingHardLimits === true
      ? `<div class="result-summary"><strong>Есть даты, соответствующие погодным ограничениям</strong><p>Сначала показаны варианты, прошедшие критические условия активности.</p></div>`
      : '';
  const warnings = (result.warnings || []).map(warning => `<p>• ${escapeHtml(warning)}</p>`).join('');
  const cards = (result.recommendations || []).map(item => {
    const date = parseLocalDate(item.date);
    const day = new Intl.DateTimeFormat('ru-RU', { day: '2-digit' }).format(date);
    const month = new Intl.DateTimeFormat('ru-RU', { month: 'short' }).format(date).replace('.', '');
    const status = item.meetsHardWeatherLimits === true
      ? '<span class="status-badge pass">✓ Условия соблюдены</span>'
      : item.meetsHardWeatherLimits === false
        ? '<span class="status-badge fail">! Есть ограничения</span>'
        : '<span class="status-badge unknown">Недостаточно данных</span>';
    const factorNames = { temperature: 'Температура', precipitation: 'Осадки', wind: 'Ветер', cloud_cover: 'Облачность' };
    const factors = (item.factors || []).map(factor => `
      <div class="factor"><span>${factorNames[factor.id] || escapeHtml(factor.id)}</span><strong>${formatNumber(factor.value, 2)} ${escapeHtml(factor.unit || '')}</strong><small>${factor.score === null ? 'Нет оценки' : `${formatNumber(factor.score, 0)}/100`} · вес ${factor.weightPercent}%</small></div>
    `).join('');
    const itemWarnings = (item.warnings || []).length
      ? `<div class="recommendation-warnings">${item.warnings.map(warning => `<p>! ${escapeHtml(warning)}</p>`).join('')}</div>` : '';
    const horoscope = item.horoscope?.text
      ? `<details class="horoscope-snippet"><summary>☾ Гороскоп ${escapeHtml(item.horoscope.sign?.name || '')}</summary><p>${escapeHtml(item.horoscope.text)}</p><p class="muted">${escapeHtml(item.horoscope.disclaimer || 'Гороскоп предназначен для развлечения.')}</p></details>` : '';
    return `
      <article class="recommendation-card">
        <div class="recommendation-top">
          <div class="recommendation-date"><div class="date-tile"><strong>${day}</strong><small>${escapeHtml(month)}</small></div><div><h3>${escapeHtml(item.weekday || formatDate(item.date, { weekday: 'long' }))}</h3><p>${escapeHtml(item.date)}</p></div></div>
          <div class="score-block"><div class="score-value">${item.score ?? '—'}<span style="font-size:11px;color:#9aa49d">/100</span></div><div class="score-caption">погода: ${formatNumber(item.weatherScore, 0)}/100</div>${status}</div>
        </div>
        <div class="recommendation-factors">${factors}</div>
        <div class="source-line">${escapeHtml(item.weatherSourceDescription || item.weatherSource || '')}<br>${item.preferredWeekday ? '✓ Предпочтительный день недели' : 'День недели не отмечен как предпочтительный'} · погода ${item.weights?.weather ?? '—'}% / день недели ${item.weights?.weekday ?? '—'}%</div>
        ${itemWarnings}${horoscope}
      </article>`;
  }).join('');

  return `${periodWarning}${warnings ? `<div class="info-note" style="margin-bottom:12px"><span class="note-symbol">ⓘ</span><span>${warnings}</span></div>` : ''}${cards ? `<div class="recommendation-list">${cards}</div>` : '<div class="panel results-empty"><h3>Нет рекомендаций</h3><p>Измените период или выберите другую активность.</p></div>'}<p class="hint" style="margin-top:12px">${escapeHtml(result.scoreMeaning || 'Итоговый балл является эвристической оценкой, а не вероятностью хорошей погоды.')}</p>`;
}

async function submitRecommendations(form) {
  const formData = new FormData(form);
  const body = {
    activity: formData.get('activity'),
    from: formData.get('from'),
    to: formData.get('to'),
    limit: Number(formData.get('limit'))
  };
  if (!body.from || !body.to || body.to < body.from) {
    showToast('Проверьте даты: окончание периода не может быть раньше начала.', 'error');
    return;
  }
  if (!state.settings?.city) {
    showToast('Сначала укажите город в настройках.', 'error');
    return;
  }
  state.lastRecommendationRequest = body;
  if (state.settings.zodiacSign) {
    const proceed = window.confirm(
      'В настройках выбран знак зодиака. Если нужных гороскопов нет в кэше, подбор может выполнить до трёх обращений к Astrology API и израсходовать месячный лимит. Продолжить?'
    );
    if (!proceed) return;
  }

  const button = form.querySelector('button[type="submit"]');
  button.disabled = true;
  button.textContent = 'Анализируем даты…';
  state.recommendationError = '';
  try {
    state.recommendation = await api('/api/recommendations', {
      method: 'POST', body: JSON.stringify(body)
    });
    renderRecommendationPage();
    showToast('Подбор дат завершён.');
  } catch (error) {
    state.recommendationError = error.message;
    showToast(`Не удалось получить рекомендации: ${error.message}. Запрос автоматически не повторялся.`, 'error');
    button.disabled = false;
    button.textContent = 'Найти подходящие даты →';
  }
}

function renderWeatherPage() {
  const city = state.weatherCity || state.settings?.city || '';
  const result = state.forecast ? renderForecast(state.forecast) : `
    <div class="panel results-empty"><span class="empty-state-icon">☼</span><h3>Прогноз для ваших планов</h3><p>Выберите горизонт от 1 до 16 дней и загрузите актуальный прогноз для сохранённого города.</p></div>`;
  app.innerHTML = `
    <div class="page-intro"><div><h2>Погода в ${escapeHtml(city || 'вашем городе')}</h2><p>Подробный краткосрочный прогноз Open-Meteo для выбранного места.</p></div></div>
    <form id="weather-form" class="weather-controls">
      <label class="form-field"><span>Город</span><input name="city" value="${escapeHtml(city)}" required></label>
      <label class="form-field"><span>Дней прогноза</span><select name="days">${[3,5,7,10,14,16].map(days => `<option value="${days}" ${state.forecastDays === days ? 'selected' : ''}>${days} дней</option>`).join('')}</select></label>
      <button class="button button-primary" type="submit">Показать прогноз</button>
    </form>
    <section id="weather-results">${result}</section>`;
}

function weatherIcon(code) {
  if ([0].includes(Number(code))) return '☀';
  if ([1, 2].includes(Number(code))) return '⛅';
  if ([3, 45, 48].includes(Number(code))) return '☁';
  if ([51, 53, 55, 56, 57, 61, 63, 65, 66, 67, 80, 81, 82].includes(Number(code))) return '☂';
  if ([71, 73, 75, 77, 85, 86].includes(Number(code))) return '❄';
  if ([95, 96, 99].includes(Number(code))) return 'ϟ';
  return '☼';
}

function renderForecast(forecast) {
  const current = forecast.current || {};
  const city = forecast.city?.displayName || forecast.city?.name || 'Выбранный город';
  const currentHtml = `
    <div class="weather-overview">
      <section class="current-weather">
        <div class="panel-kicker">СЕЙЧАС · ${escapeHtml(current.time || '')}</div>
        <h3>${escapeHtml(city)}</h3>
        <div class="current-temp">${formatNumber(current.temperature, 1)}°</div>
        <div class="current-description">${escapeHtml(current.description || 'Текущие условия')}</div>
        <div class="current-weather-meta">
          <div>Ощущается<strong>${formatNumber(current.apparentTemperature, 1)}°</strong></div>
          <div>Осадки<strong>${formatNumber(current.precipitation, 1)} мм</strong></div>
          <div>Ветер<strong>${formatNumber(current.windSpeed, 1)} км/ч</strong></div>
        </div>
      </section>
      <section class="panel weather-side-note"><div class="panel-kicker">О ПРОГНОЗЕ</div><h3>Ближайшие дни</h3><p>Данные помогают ориентироваться в краткосрочных погодных условиях. Для дат дальше 16 дней DayPick использует другие климатические источники в подборе дат.</p></section>
    </div>`;
  const daily = (forecast.days || []).map(day => `
    <article class="forecast-day">
      <div class="forecast-date">${escapeHtml(formatDate(day.date, { weekday: 'short', day: 'numeric', month: 'short' }))}</div>
      <div class="forecast-weather-icon">${weatherIcon(day.weatherCode)}</div>
      <strong>${escapeHtml(day.description || '—')}</strong>
      <p class="forecast-range">${formatNumber(day.temperatureMax, 0)}° / ${formatNumber(day.temperatureMin, 0)}°</p>
      <div class="forecast-details"><span>Осадки: ${formatNumber(day.precipitationProbabilityMax, 0)}%</span><span>Ветер: ${formatNumber(day.windSpeedMax, 1)} км/ч</span></div>
    </article>`).join('');
  return `${currentHtml}<div class="forecast-grid">${daily}</div>`;
}

async function submitWeather(form) {
  const formData = new FormData(form);
  const city = String(formData.get('city') || '').trim();
  const days = Number(formData.get('days'));
  if (!city || !Number.isInteger(days) || days < 1 || days > 16) {
    showToast('Укажите город и срок прогноза от 1 до 16 дней.', 'error');
    return;
  }
  state.forecastDays = days;
  state.weatherCity = city;
  const button = form.querySelector('button[type="submit"]');
  button.disabled = true;
  button.textContent = 'Загружаем…';
  try {
    state.forecast = await api(`/api/weather/forecast?city=${encodeURIComponent(city)}&days=${days}`);
    renderWeatherPage();
  } catch (error) {
    state.weatherError = error.message;
    showToast(error.message, 'error');
    button.disabled = false;
    button.textContent = 'Показать прогноз';
  }
}

function signOptions(selected) {
  return `<option value="">Не выбран</option>${state.signs.map(sign => `<option value="${escapeHtml(sign.id)}" ${sign.id === selected ? 'selected' : ''}>${escapeHtml(sign.name)}</option>`).join('')}`;
}

function renderHoroscopePage() {
  const selectedSign = state.horoscope?.sign?.id || state.settings?.zodiacSign || '';
  const date = state.horoscope?.date || state.selectedDate || localDateString(new Date());
  const result = state.horoscope ? `
    <div class="eyebrow">${escapeHtml(state.horoscope.source || 'ASTROLOGY API')}${state.horoscope.stale ? ' · СОХРАНЁННЫЙ ОТВЕТ' : ''}</div>
    <h3>${escapeHtml(state.horoscope.sign?.name || 'Гороскоп')}</h3>
    <div class="horoscope-date">${escapeHtml(formatDate(state.horoscope.date, { weekday: 'long', day: 'numeric', month: 'long', year: 'numeric' }))}</div>
    <div class="horoscope-text">${escapeHtml(state.horoscope.text || 'Текст гороскопа отсутствует.')}</div>
    <div class="horoscope-disclaimer">${escapeHtml(state.horoscope.disclaimer || 'Гороскоп носит развлекательный характер и не является достоверным прогнозом.')}</div>
  ` : `
    <div class="empty-state"><span class="empty-state-icon">☾</span><strong>Гороскоп появится здесь</strong><p>Выберите знак и дату, затем нажмите кнопку просмотра. Запрос не выполняется автоматически.</p></div>`;
  app.innerHTML = `
    <div class="page-intro"><div><h2>Ваш гороскоп</h2><p>Просматривайте гороскоп отдельно от подбора дат — для любой выбранной даты.</p></div></div>
    <div class="horoscope-layout">
      <section class="horoscope-intro-card">
        <div class="horoscope-symbol">☾</div>
        <div class="panel-kicker" style="color:#bfd0be">ЗВЁЗДЫ НА СЕГОДНЯ</div>
        <h3>Небольшая подсказка к вашему дню</h3>
        <p>Гороскоп — развлекательное дополнение. Он не влияет на числовую оценку и ранжирование рекомендаций DayPick.</p>
      </section>
      <section class="panel form-card">
        <form id="horoscope-form">
          <label class="form-field"><span>Знак зодиака</span><select name="sign" required>${signOptions(selectedSign)}</select></label>
          <label class="form-field"><span>Дата</span><input type="date" name="date" required value="${escapeHtml(date)}"></label>
          <div class="info-note warning"><span class="note-symbol">ⓘ</span><span>Если ответ отсутствует в кэше, просмотр может израсходовать одно использование месячного лимита Astrology API. Не повторяйте запрос при ошибке до проверки причины.</span></div>
          <button class="button button-primary" type="submit" style="width:100%;margin-top:15px">Посмотреть гороскоп</button>
        </form>
        <div class="panel" style="margin-top:16px;box-shadow:none"><div class="panel-body horoscope-result">${result}</div></div>
      </section>
    </div>`;
}

async function submitHoroscope(form) {
  const formData = new FormData(form);
  const sign = String(formData.get('sign') || '');
  const date = String(formData.get('date') || '');
  if (!sign || !date) {
    showToast('Выберите знак зодиака и дату.', 'error');
    return;
  }
  const proceed = window.confirm(
    'Если гороскоп для этого знака и даты отсутствует в кэше, запрос может израсходовать одно использование месячного лимита Astrology API. Продолжить?'
  );
  if (!proceed) return;

  const button = form.querySelector('button[type="submit"]');
  button.disabled = true;
  button.textContent = 'Получаем гороскоп…';
  try {
    state.horoscope = await api(`/api/horoscope?sign=${encodeURIComponent(sign)}&date=${encodeURIComponent(date)}`);
    renderHoroscopePage();
    showToast('Гороскоп загружен.');
  } catch (error) {
    state.horoscopeError = error.message;
    showToast(`Не удалось получить гороскоп: ${error.message}. Запрос автоматически не повторялся.`, 'error');
    button.disabled = false;
    button.textContent = 'Посмотреть гороскоп';
  }
}

function renderSettingsPage() {
  const settings = state.settings || {
    city: '', zodiacSign: '', preferredWeekdays: Object.fromEntries(WEEKDAYS.map(([key]) => [key, true]))
  };
  const weekdays = WEEKDAYS.map(([key, label]) => `
    <label class="weekday-option"><input type="checkbox" name="${key}" ${settings.preferredWeekdays?.[key] ? 'checked' : ''}><span>${label}</span></label>
  `).join('');
  const cityResults = state.citySuggestions.length ? `
    <div class="city-results">${state.citySuggestions.map((city, index) => `
      <button class="city-option" type="button" data-action="choose-city" data-city-index="${index}"><span>${escapeHtml(city.displayName || city.name)}</span><small>${escapeHtml(city.timezone || '')}</small></button>
    `).join('')}</div>` : '';
  const selectedSignName = state.signs.find(sign => sign.id === settings.zodiacSign)?.name || 'Не выбран';
  app.innerHTML = `
    <div class="page-intro"><div><h2>Персональные настройки</h2><p>Эти данные используются для прогноза и подбора подходящих дат.</p></div></div>
    <div class="settings-grid">
      <section class="panel settings-section">
        <h3>Мои предпочтения</h3><p>Укажите место, знак зодиака и дни недели, которые вам удобнее для планов.</p>
        <form id="settings-form">
          <div class="form-field"><span>Город</span><div class="city-search-row"><input id="settings-city" class="input-control" name="city" value="${escapeHtml(state.citySearchQuery || settings.city)}" maxlength="100" placeholder="Например, Минск"><button class="button button-secondary" type="button" data-action="search-city">Найти</button></div><div id="city-search-results">${cityResults}</div><small class="hint">Сначала найдите город и выберите точный вариант из списка.</small></div>
          <label class="form-field"><span>Знак зодиака</span><select name="zodiacSign">${signOptions(settings.zodiacSign)}</select></label>
          <div class="form-field"><span>Предпочтительные дни недели</span><div class="weekday-grid">${weekdays}</div><small class="hint">Предпочтительный день получает дополнительный вес в итоговой оценке рекомендаций.</small></div>
          <div class="settings-actions"><button class="button button-primary" type="submit">Сохранить настройки</button></div>
        </form>
      </section>
      <aside class="settings-aside">
        <section class="profile-card">
          <div class="profile-avatar">✳</div><h3>Ваш профиль DayPick</h3><p>Персональное пространство для календаря и выбора подходящих дней.</p>
          <div class="profile-detail"><span>Город</span><strong>${escapeHtml(settings.city || 'Не указан')}</strong></div>
          <div class="profile-detail"><span>Знак зодиака</span><strong>${escapeHtml(selectedSignName)}</strong></div>
          <div class="profile-detail"><span>Предпочтительных дней</span><strong>${WEEKDAYS.filter(([key]) => settings.preferredWeekdays?.[key]).length} из 7</strong></div>
        </section>
        <section class="panel settings-section">
          <div class="panel-kicker">ВАЖНО</div><h3 style="margin-top:7px">О гороскопах</h3>
          <p style="margin-bottom:0">Гороскопы загружаются только по запросу или при подборе дат. При отсутствии ответа в кэше обращение расходует месячную квоту внешнего Astrology API. Гороскоп не влияет на баллы рекомендаций.</p>
        </section>
      </aside>
    </div>`;
}

async function searchCities() {
  const input = document.getElementById('settings-city');
  const query = input?.value.trim();
  state.citySearchQuery = query || '';
  if (!query || query.length < 2) {
    showToast('Введите не менее двух символов для поиска города.', 'error');
    return;
  }
  const button = document.querySelector('[data-action="search-city"]');
  if (button) { button.disabled = true; button.textContent = 'Поиск…'; }
  try {
    state.citySuggestions = await api(`/api/weather/cities?name=${encodeURIComponent(query)}&limit=5`);
    renderSettingsPage();
    if (!state.citySuggestions.length) showToast('По этому запросу города не найдены.', 'error');
  } catch (error) {
    showToast(error.message, 'error');
    if (button) { button.disabled = false; button.textContent = 'Найти'; }
  }
}

async function saveSettings(form) {
  const formData = new FormData(form);
  const weekdays = {};
  WEEKDAYS.forEach(([key]) => {
    weekdays[key] = form.querySelector(`input[name="${key}"]`).checked;
  });
  const body = {
    city: String(formData.get('city') || '').trim(),
    zodiacSign: String(formData.get('zodiacSign') || ''),
    preferredWeekdays: weekdays
  };
  try {
    state.settings = await api('/api/settings', { method: 'PUT', body: JSON.stringify(body) });
    state.citySuggestions = [];
    state.citySearchQuery = body.city;
    renderSettingsPage();
    showToast('Настройки сохранены.');
  } catch (error) {
    showToast(error.message, 'error');
  }
}

function openEventDialog(event = null) {
  eventForm.reset();
  document.getElementById('event-id').value = event?.id || '';
  document.getElementById('event-title').value = event?.title || '';
  document.getElementById('event-description').value = event?.description || '';
  document.getElementById('event-start').value = event?.start || `${state.selectedDate}T10:00`;
  document.getElementById('event-end').value = event?.end || `${state.selectedDate}T11:00`;
  document.getElementById('event-location').value = event?.location || '';
  document.getElementById('event-color').value = event?.color || '#6e927b';
  document.getElementById('event-all-day').checked = Boolean(event?.allDay);
  document.getElementById('event-reminders-enabled').checked = event?.remindersEnabled !== false;
  document.getElementById('event-dialog-title').textContent = event ? 'Изменить событие' : 'Новое событие';
  document.getElementById('event-delete').hidden = !event;
  eventDialog.showModal();
  document.getElementById('event-title').focus();
}

function closeEventDialog() {
  if (eventDialog.open) eventDialog.close();
}

async function saveEvent(form) {
  const id = document.getElementById('event-id').value;
  const body = {
    title: document.getElementById('event-title').value.trim(),
    description: document.getElementById('event-description').value,
    start: document.getElementById('event-start').value,
    end: document.getElementById('event-end').value,
    allDay: document.getElementById('event-all-day').checked,
    remindersEnabled: document.getElementById('event-reminders-enabled').checked,
    location: document.getElementById('event-location').value.trim(),
    color: document.getElementById('event-color').value
  };
  try {
    await api(id ? `/api/events/${encodeURIComponent(id)}` : '/api/events', {
      method: id ? 'PUT' : 'POST', body: JSON.stringify(body)
    });
    closeEventDialog();
    await loadCalendarEvents();
    renderCalendar();
    showToast(id ? 'Событие обновлено.' : 'Событие добавлено.');
  } catch (error) {
    showToast(error.message, 'error');
  }
}

async function deleteEvent() {
  const id = document.getElementById('event-id').value;
  if (!id) return;
  if (!window.confirm('Удалить это событие?')) return;
  try {
    await api(`/api/events/${encodeURIComponent(id)}`, { method: 'DELETE' });
    closeEventDialog();
    await loadCalendarEvents();
    renderCalendar();
    showToast('Событие удалено.');
  } catch (error) {
    showToast(error.message, 'error');
  }
}

async function refreshSettings() {
  try {
    state.settings = await api('/api/settings');
  } catch (error) {
    showToast(`Не удалось загрузить настройки: ${error.message}`, 'error');
    state.settings = null;
  }
}

async function initialize() {
  const criteriaEditor = document.getElementById('activity-criteria-editor');
  if (criteriaEditor) criteriaEditor.innerHTML = renderActivityCriteriaEditor();
  updateActivityWeightsSummary();

  try {
    await api('/api/health');
    setServerStatus(true, 'Сервер работает');
  } catch {
    setServerStatus(false, 'Сервер недоступен');
  }

  const [settingsResult, signsResult] = await Promise.allSettled([
    api('/api/settings'), api('/api/horoscope/signs')
  ]);
  if (settingsResult.status === 'fulfilled') state.settings = settingsResult.value;
  if (signsResult.status === 'fulfilled') state.signs = signsResult.value;

  if (!state.signs.length) {
    state.signs = [
      ['aries', 'Овен'], ['taurus', 'Телец'], ['gemini', 'Близнецы'], ['cancer', 'Рак'],
      ['leo', 'Лев'], ['virgo', 'Дева'], ['libra', 'Весы'], ['scorpio', 'Скорпион'],
      ['sagittarius', 'Стрелец'], ['capricorn', 'Козерог'], ['aquarius', 'Водолей'], ['pisces', 'Рыбы']
    ].map(([id, name]) => ({ id, name }));
  }

  await loadCalendarEvents();
  renderCalendar();
}

document.addEventListener('click', async event => {
  const viewButton = event.target.closest('[data-view]');
  if (viewButton) {
    setView(viewButton.dataset.view);
    return;
  }

  const target = event.target.closest('[data-action]');
  if (!target) return;
  const action = target.dataset.action;

  switch (action) {
    case 'previous-month':
      state.calendarDate = addMonths(state.calendarDate, -1);
      await loadCalendarEvents();
      renderCalendar();
      break;
    case 'next-month':
      state.calendarDate = addMonths(state.calendarDate, 1);
      await loadCalendarEvents();
      renderCalendar();
      break;
    case 'today':
      state.calendarDate = new Date();
      state.selectedDate = localDateString(new Date());
      await loadCalendarEvents();
      renderCalendar();
      break;
    case 'select-date': {
      const date = target.dataset.date;
      state.selectedDate = date;
      const parsed = parseLocalDate(date);
      state.calendarDate = new Date(parsed.getFullYear(), parsed.getMonth(), 1);
      renderCalendar();
      break;
    }
    case 'new-event':
      openEventDialog();
      break;
    case 'edit-event': {
      const item = state.events.find(candidate => String(candidate.id) === target.dataset.eventId);
      if (item) openEventDialog(item);
      break;
    }
    case 'close-event':
      closeEventDialog();
      break;
    case 'delete-event':
      await deleteEvent();
      break;
    case 'create-activity':
      openActivityDialog();
      break;
    case 'edit-activity': {
      const profile = state.activityProfiles?.find(item => item.id === target.dataset.activityId);
      if (profile && !profile.builtIn) openActivityDialog(profile);
      break;
    }
    case 'delete-activity':
      await deleteActivityProfile(target.dataset.activityId);
      break;
    case 'retry-activities':
      await refreshActivityProfiles(true);
      break;
    case 'close-activity':
      if (activityDialog.open) activityDialog.close();
      break;
    case 'search-city':
      await searchCities();
      break;
    case 'choose-city': {
      const selected = state.citySuggestions[Number(target.dataset.cityIndex)];
      if (selected) {
        document.getElementById('settings-city').value = selected.name;
        state.citySearchQuery = selected.name;
        state.citySuggestions = [];
        document.getElementById('city-search-results').innerHTML = '';
        showToast(`Выбран город: ${selected.displayName || selected.name}`);
      }
      break;
    }
  }
});

document.addEventListener('change', event => {
  if (event.target.id === 'activity-template') {
    const profile = state.activityProfiles?.find(item => item.id === event.target.value && item.builtIn);
    if (profile) applyActivityProfileToForm(profile, true);
    updateActivityWeightsSummary();
  }
  if (event.target.name?.startsWith('enabled_') || event.target.name?.startsWith('weight_')) {
    updateActivityWeightsSummary();
  }
  if (event.target.id === 'event-all-day' && event.target.checked) {
    const start = document.getElementById('event-start');
    const end = document.getElementById('event-end');
    const date = start.value.slice(0, 10) || state.selectedDate;
    start.value = `${date}T00:00`;
    end.value = `${addDays(date, 1)}T00:00`;
  }
});

document.addEventListener('input', event => {
  if (event.target.id === 'settings-city') {
    state.citySearchQuery = event.target.value;
  }
});

document.addEventListener('submit', async event => {
  const form = event.target;
  if (form.id === 'activity-form') {
    event.preventDefault();
    await saveActivityProfile(form);
  } else if (form.id === 'event-form') {
    event.preventDefault();
    await saveEvent(form);
  } else if (form.id === 'settings-form') {
    event.preventDefault();
    await saveSettings(form);
  } else if (form.id === 'recommendation-form') {
    event.preventDefault();
    await submitRecommendations(form);
  } else if (form.id === 'weather-form') {
    event.preventDefault();
    await submitWeather(form);
  } else if (form.id === 'horoscope-form') {
    event.preventDefault();
    await submitHoroscope(form);
  }
});

initialize();

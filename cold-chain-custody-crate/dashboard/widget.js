/* V4.2: configurable lid polarity, raw value diagnostics and explicit stale status. */

/* =========================================================
   CRATE MONITOR V4.0
   MINIMAL TELEMETRY DASHBOARD
   COMPLETE JAVASCRIPT CONTROLLER
   ========================================================= */

/* HARDWARE CONFIGURATION — verify these against the device firmware before enabling.
   The default methods and feedback keys are assumptions, not discovered device capabilities. */
// Controls enabled; firmware must implement the configured RPC methods.
const RPC = {
  buzzer: { enabled: true, method: 'setBuzzer', params: on => on, feedback: 'buzzerState' },
  fan:    { enabled: true, method: 'setFan',    params: on => on, feedback: 'fanState' }
};

/* =========================================================
   SECTION 01 — SHARED TIME RANGE CONTROLLER
   ========================================================= */

(function tbAiTimeRanges(ctx) {

  var api = window.tbAiTimeRanges;

  if (!api || api.version !== 8) {

    if (api) {
      api.sync = api.schedule = function () {};
    }

    api = window.tbAiTimeRanges = {
      version: 8,
      contexts: [],
      watchers: [],
      timer: null
    };

    var MAX_BUCKETS = 500;

    var style = document.createElement('style');

    style.textContent = [
      '.tb-ai-range { display: inline-flex; align-items: center; flex: none; gap: 2px; padding: 3px; border-radius: 10px;',
      'max-width: 100%; box-sizing: border-box; overflow-x: auto; scrollbar-width: thin;',
      'text-transform: none; letter-spacing: normal;',
      'background: color-mix(in srgb, var(--tb-ai-text, rgba(0,0,0,.87)) 6%, transparent); }',

      '.tb-ai-range__btn { min-width: 40px; padding: 3px 10px; border: none; border-radius: 7px; background: transparent;',
      'color: var(--tb-ai-text-secondary, rgba(0,0,0,.54)); font: inherit; font-size: 12px; font-weight: 500;',
      'line-height: 18px; cursor: pointer; transition: background .15s ease, color .15s ease; }',

      '.tb-ai-range__btn:hover { color: var(--tb-ai-text, rgba(0,0,0,.87)); }',

      '.tb-ai-range__btn--active, .tb-ai-range__btn--active:hover {',
      'background: var(--tb-ai-primary, var(--tb-primary-500, #00695C));',
      'color: var(--tb-ai-on-primary, var(--tb-primary-contrast-500, #FFFFFF)); }',

      '.tb-ai-range > * { flex: none; }',

      '.tb-ai-range--widget { margin-top: 6px; }',

      '.tb-widget-title:has(.tb-ai-range--widget) { min-width: 0 !important; max-height: none !important; overflow: visible !important; }',

      '.tb-ai-range__custom { display: inline-flex; align-items: center; min-width: 0; }',

      '.tb-ai-range__custom .tb-timewindow { display: inline-flex !important; align-items: center; gap: 4px; margin: 0 !important;',
      'padding: 3px 10px !important; border-radius: 7px; cursor: pointer;',
      'transition: background .15s ease, color .15s ease;',
      'color: var(--tb-ai-text-secondary, rgba(0,0,0,.54)) !important; font-size: 12px !important; font-weight: 500 !important;',
      'line-height: 18px !important; }',

      '.tb-ai-range__custom .tb-timewindow:hover { color: var(--tb-ai-text, rgba(0,0,0,.87)) !important; }',

      '.tb-ai-range__custom tb-icon { font-size: 16px !important; width: 16px !important; height: 16px !important;',
      'min-width: 16px; line-height: 16px !important; color: inherit !important; }',

      '.tb-ai-range__custom .tb-timewindow-label { font: inherit !important; color: inherit !important; max-width: 220px;',
      'overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }',

      '.tb-ai-range__custom:not(.tb-ai-range__custom--active) .tb-timewindow-label { display: none !important; }',

      '.tb-ai-range__custom:not(.tb-ai-range__custom--active) .tb-timewindow::after { content: "Custom"; }',

      '.tb-ai-range__custom--active .tb-timewindow, .tb-ai-range__custom--active .tb-timewindow:hover {',
      'background: var(--tb-ai-primary, var(--tb-primary-500, #00695C));',
      'color: var(--tb-ai-on-primary, var(--tb-primary-contrast-500, #FFFFFF)) !important; }',

      '[data-tb-ai-time-range]:empty, [data-tb-ai-time-range-own]:empty { display: none; }',

      '*:has(> [data-tb-ai-time-range]:not(:empty)) { flex-wrap: wrap !important; row-gap: 8px; overflow-x: visible !important; }',

      '*:has(> [data-tb-ai-time-range]:not(:empty)) > :not([data-tb-ai-time-range]) { min-width: 0; max-width: 100%;',
      'overflow-x: auto; scrollbar-width: thin; }'

    ].join('\n');

    document.head.appendChild(style);

    /* QUICK TIME RANGE CONFIGURATION */

    var QUICK = {

      CURRENT_HOUR: ['This hour', 1],
      CURRENT_DAY: ['Today', 24],
      CURRENT_DAY_SO_FAR: ['Today', 24],

      YESTERDAY: ['Yesterday', 24],
      DAY_BEFORE_YESTERDAY: ['Day before', 24],
      THIS_DAY_LAST_WEEK: ['Day last week', 24],

      CURRENT_WEEK: ['This week', 168],
      CURRENT_WEEK_ISO: ['This week', 168],

      CURRENT_WEEK_SO_FAR: ['Week to date', 168],
      CURRENT_WEEK_ISO_SO_FAR: ['Week to date', 168],

      PREVIOUS_WEEK: ['Last week', 168],
      PREVIOUS_WEEK_ISO: ['Last week', 168],

      CURRENT_MONTH: ['This month', 744],
      CURRENT_MONTH_SO_FAR: ['Month to date', 744],
      PREVIOUS_MONTH: ['Last month', 744],

      CURRENT_QUARTER: ['This quarter', 2208],
      CURRENT_QUARTER_SO_FAR: ['Quarter to date', 2208],
      PREVIOUS_QUARTER: ['Last quarter', 2208],

      CURRENT_HALF_YEAR: ['This half-year', 4392],
      CURRENT_HALF_YEAR_SO_FAR: ['Half-year to date', 4392],
      PREVIOUS_HALF_YEAR: ['Last half-year', 4392],

      CURRENT_YEAR: ['This year', 8760],
      CURRENT_YEAR_SO_FAR: ['Year to date', 8760],
      PREVIOUS_YEAR: ['Last year', 8760]

    };

    var label = function (key) {

      if (QUICK[key]) {
        return QUICK[key][0];
      }

      var ms = Number(key);

      var minute = 60000;
      var hour = 3600000;
      var day = 86400000;
      var year = 365 * day;

      if (ms % year === 0) {
        return (ms / year) + 'y';
      }

      if (ms % day === 0 && ms > day) {
        return (ms / day) + 'd';
      }

      if (ms % hour === 0) {
        return (ms / hour) + 'h';
      }

      return Math.max(
        1,
        Math.round(ms / minute)
      ) + 'm';

    };

    var spanMs = function (key) {

      return QUICK[key]
        ? QUICK[key][1] * 3600000
        : Number(key);

    };

    var order = function (a, b) {

      var quickA = QUICK[a] ? 1 : 0;
      var quickB = QUICK[b] ? 1 : 0;

      if (quickA !== quickB) {
        return quickA - quickB;
      }

      if (spanMs(a) !== spanMs(b)) {
        return spanMs(a) - spanMs(b);
      }

      var pastA =
        quickA && a.indexOf('CURRENT_') !== 0 ? 1 : 0;

      var pastB =
        quickB && b.indexOf('CURRENT_') !== 0 ? 1 : 0;

      return pastA - pastB ||
        (a < b ? -1 : a > b ? 1 : 0);

    };

    /* ANGULAR WIDGET DISCOVERY */

    var rootView = function () {

      for (var i = api.contexts.length - 1; i >= 0; i--) {

        var context = api.contexts[i];

        var ref =
          context.changeDetectorValue ||
          context.containerChangeDetectorValue;

        if (ref && ref._lView) {
          return ref._lView;
        }

      }

      return null;

    };

    var widgets = function () {

      var found = [];
      var seen = new Set();
      var stack = [rootView()];

      while (stack.length) {

        var node = stack.pop();

        if (!Array.isArray(node) || seen.has(node)) {
          continue;
        }

        seen.add(node);

        for (var i = 0; i < node.length; i++) {

          var item = node[i];

          if (Array.isArray(item)) {

            stack.push(item);

          } else if (
            item &&
            typeof item.onTimewindowChanged === 'function' &&
            item.widget &&
            item.widgetContext &&
            item.elementRef &&
            found.indexOf(item) < 0
          ) {

            found.push(item);

          }

        }

      }

      return found;

    };

    var ranges = function (widget) {

      var config = widget.widget.config || {};

      var tw =
        config.useDashboardTimewindow === false &&
        config.timewindow;

      if (!tw) {
        return null;
      }

      var realtime =
        (tw.realtime && tw.realtime.advancedParams) || {};

      var history =
        (tw.history && tw.history.advancedParams) || {};

      var options = [];

      var add = function (key) {

        key = String(key);

        if (
          (QUICK[key] || Number(key) > 0) &&
          options.indexOf(key) < 0
        ) {

          options.push(key);

        }

      };

      if (
        Array.isArray(config.tbAiTimeRanges) &&
        config.tbAiTimeRanges.length
      ) {

        config.tbAiTimeRanges.forEach(add);

      } else {

        (realtime.allowedLastIntervals || []).forEach(add);

        (realtime.allowedQuickIntervals || [])
          .concat(history.allowedQuickIntervals || [])
          .forEach(add);

      }

      options.sort(order);

      return options.length > 1 ? options : null;

    };

    var current = function (widget) {

      var tw = widget.widget.config.timewindow || {};

      if (tw.selectedTab === 1) {

        var history = tw.history || {};

        return history.historyType === 2
          ? history.quickInterval
          : 'custom';

      }

      var realtime = tw.realtime || {};

      if (realtime.realtimeType === 1) {
        return realtime.quickInterval;
      }

      return realtime.realtimeType === 0 ||
        realtime.realtimeType === undefined
        ? String(realtime.timewindowMs)
        : 'custom';

    };

    var bucket = function (window, key, configName) {

      var params = window.advancedParams || {};

      var agg =
        params[configName] &&
        params[configName][key];

      return Math.max(
        (agg && agg.defaultAggInterval) || 1000,
        Math.ceil(spanMs(key) / MAX_BUCKETS)
      );

    };

    var clone = function (value) {

      return value === undefined
        ? undefined
        : JSON.parse(JSON.stringify(value));

    };

    var remember = function (widget) {

      if (!widget.tbAiOwn) {

        var own = widget.widget.config.timewindow || {};

        widget.tbAiOwn = {

          aggregation: clone(own.aggregation),
          window: clone(own.realtime),
          history: clone(own.history)

        };

      }

    };

    var spanOf = function (tw) {

      if (tw.selectedTab === 1) {

        var history = tw.history || {};

        if (history.historyType === 2) {
          return spanMs(history.quickInterval);
        }

        if (
          history.historyType === 1 &&
          history.fixedTimewindow
        ) {

          return history.fixedTimewindow.endTimeMs -
            history.fixedTimewindow.startTimeMs;

        }

        return history.timewindowMs || 0;

      }

      var realtime = tw.realtime || {};

      return realtime.realtimeType === 1
        ? spanMs(realtime.quickInterval)
        : realtime.timewindowMs || 0;

    };

    var ownParams = function (widget, tw) {

      [
        ['realtime', widget.tbAiOwn.window],
        ['history', widget.tbAiOwn.history]

      ].forEach(function (pair) {

        if (pair[1] && pair[1].advancedParams) {

          tw[pair[0]] = Object.assign(
            {},
            tw[pair[0]],
            {
              advancedParams: clone(pair[1].advancedParams)
            }
          );

        }

      });

    };

    var customBucket = function (widget, tw) {

      var span = spanOf(tw);

      var config =
        (((widget.tbAiOwn.window || {}).advancedParams) || {})
          .lastAggIntervalsConfig || {};

      var keys = Object.keys(config)
        .map(Number)
        .filter(function (ms) {
          return ms > 0;
        })
        .sort(function (a, b) {
          return a - b;
        });

      var preset = keys.filter(function (ms) {

        return ms >= span;

      })[0] || keys[keys.length - 1];

      var bucket = preset
        ? config[String(preset)].defaultAggInterval
        : 0;

      return Math.max(

        Math.min(bucket || 0, Math.floor(span / 2)),
        Math.ceil(span / MAX_BUCKETS),
        1000

      );

    };

    var apply = function (widget, key) {

      remember(widget);

      var tw = JSON.parse(
        JSON.stringify(widget.widget.config.timewindow || {})
      );

      if (widget.tbAiOwn.aggregation) {

        tw.aggregation = clone(widget.tbAiOwn.aggregation);

      }

      ownParams(widget, tw);

      if (!QUICK[key]) {

        tw.selectedTab = 0;

        tw.realtime = Object.assign(
          {},
          tw.realtime,
          {
            realtimeType: 0,
            timewindowMs: Number(key)
          }
        );

        tw.realtime.interval = bucket(
          tw.realtime,
          key,
          'lastAggIntervalsConfig'
        );

      } else if (key.indexOf('CURRENT_') === 0) {

        tw.selectedTab = 0;

        tw.realtime = Object.assign(
          {},
          tw.realtime,
          {
            realtimeType: 1,
            quickInterval: key
          }
        );

        tw.realtime.interval = bucket(
          tw.realtime,
          key,
          'quickAggIntervalsConfig'
        );

      } else {

        tw.selectedTab = 1;

        tw.history = Object.assign(
          {},
          tw.history,
          {
            historyType: 2,
            quickInterval: key
          }
        );

        tw.history.interval = bucket(
          tw.history,
          key,
          'quickAggIntervalsConfig'
        );

      }

      widget.widget.config.timewindow = tw;

      widget.onTimewindowChanged(tw);

    };

    var anchorOf = function (widget) {

      if (
        widget.tbAiAnchor &&
        widget.tbAiAnchor.isConnected
      ) {

        return widget.tbAiAnchor;

      }

      var element = widget.elementRef.nativeElement;

      var container =
        element.closest('tb-widget-container') ||
        element.parentElement;

      widget.tbAiAnchor =
        container && container.querySelector('tb-timewindow');

      return widget.tbAiAnchor;

    };

    var hide = function (anchor) {

      var control = anchor.parentElement;

      if (
        control &&
        control.classList.contains('tb-ai-range')
      ) {

        control.insertAdjacentElement(
          'beforebegin',
          anchor
        );

        if (
          control.classList.contains('tb-ai-range--widget')
        ) {

          control.remove();

        }

      }

      anchor.classList.remove(
        'tb-ai-range__custom',
        'tb-ai-range__custom--active'
      );

      anchor.style.display = 'none';

    };

    var render = function (
      control,
      targets,
      options,
      anchor
    ) {

      control.tbAiRangeWidgets = targets;

      var active = current(targets[0]);

      var custom = options.indexOf(active) < 0;

      if (anchor) {

        anchor.style.display = '';

        anchor.classList.add('tb-ai-range__custom');

        anchor.classList.toggle(
          'tb-ai-range__custom--active',
          custom
        );

        if (
          anchor.parentElement !== control ||
          control.lastElementChild !== anchor
        ) {

          control.appendChild(anchor);

        }

      }

      var key = options.join(',') + '|' + active;

      if (control.getAttribute('data-key') === key) {
        return;
      }

      control.setAttribute('data-key', key);

      control.querySelectorAll('.tb-ai-range__btn')
        .forEach(function (button) {
          button.remove();
        });

      options.forEach(function (key) {

        var button = document.createElement('button');

        button.type = 'button';

        button.className =
          'tb-ai-range__btn' +
          (key === active
            ? ' tb-ai-range__btn--active'
            : '');

        button.setAttribute('data-range', key);

        button.textContent = label(key);

        control.insertBefore(
          button,
          anchor && anchor.parentElement === control
            ? anchor
            : null
        );

      });

    };

    var follow = function (marker, members) {

      members.forEach(remember);

      var leader = JSON.stringify(
        members[0].widget.config.timewindow || {}
      );

      if (
        marker.tbAiLeader !== undefined &&
        marker.tbAiLeader !== leader
      ) {

        members.slice(1).forEach(function (widget) {

          var tw = JSON.parse(leader);

          var own = widget.tbAiOwn.aggregation;

          ownParams(widget, tw);

          if (own) {

            tw.aggregation = clone(own);

            var window = tw.selectedTab === 1
              ? tw.history
              : tw.realtime;

            if (
              window &&
              own.type &&
              own.type !== 'NONE'
            ) {

              window.interval = customBucket(widget, tw);

            }

          }

          widget.widget.config.timewindow = tw;

          widget.onTimewindowChanged(tw);

        });

      }

      marker.tbAiLeader = leader;

    };

    var windowFor = function (key) {

      var tw = {

        aggregation: {
          type: 'NONE',
          limit: 50000
        }

      };

      if (!QUICK[key]) {

        tw.selectedTab = 0;

        tw.realtime = {
          realtimeType: 0,
          timewindowMs: Number(key)
        };

      } else if (key.indexOf('CURRENT_') === 0) {

        tw.selectedTab = 0;

        tw.realtime = {
          realtimeType: 1,
          quickInterval: key
        };

      } else {

        tw.selectedTab = 1;

        tw.history = {
          historyType: 2,
          quickInterval: key
        };

      }

      return tw;

    };

    var windowOf = function (tw) {

      var pick = function (source, names) {

        var picked = {};

        names.forEach(function (name) {

          if (source && source[name] !== undefined) {

            picked[name] = clone(source[name]);

          }

        });

        return picked;

      };

      var copy = {

        selectedTab: tw.selectedTab || 0,

        aggregation: {
          type: 'NONE',
          limit: 50000
        }

      };

      if (copy.selectedTab === 1) {

        copy.history = pick(
          tw.history,
          [
            'historyType',
            'timewindowMs',
            'quickInterval',
            'fixedTimewindow'
          ]
        );

      } else {

        copy.realtime = pick(
          tw.realtime,
          [
            'realtimeType',
            'timewindowMs',
            'quickInterval'
          ]
        );

      }

      return copy;

    };

    var notify = function (watcher, tw) {

      var key = JSON.stringify(tw);

      if (watcher.last === key) {
        return;
      }

      watcher.last = key;

      try {

        watcher.callback(JSON.parse(key));

      } catch (error) {

        console.error(error);

      }

    };

    var renderOwn = function (watcher) {

      document.querySelectorAll('[data-tb-ai-time-range-own]')
        .forEach(function (control) {

          if (
            control.getAttribute('data-tb-ai-time-range-own')
              !== watcher.own
          ) {

            return;

          }

          control.classList.add('tb-ai-range');

          control.tbAiOwnWatcher = watcher;

          var key =
            watcher.options.join(',') +
            '|' +
            watcher.active;

          if (control.getAttribute('data-key') === key) {
            return;
          }

          control.setAttribute('data-key', key);

          control.querySelectorAll('.tb-ai-range__btn')
            .forEach(function (button) {

              button.remove();

            });

          watcher.options.forEach(function (option) {

            var button = document.createElement('button');

            button.type = 'button';

            button.className =
              'tb-ai-range__btn' +
              (option === watcher.active
                ? ' tb-ai-range__btn--active'
                : '');

            button.setAttribute('data-range', option);

            button.textContent = label(option);

            control.appendChild(button);

          });

        });

    };

    var followEmbedded = function (watcher) {

      var embeds = Array.prototype.filter.call(

        document.querySelectorAll('tb-dashboard-state'),

        function (embed) {

          return embed.getAttribute('stateId') ===
            watcher.stateId;

        }

      );

      if (!embeds.length) {
        return;
      }

      var members = widgets().filter(function (widget) {

        var config = widget.widget.config || {};

        var element = widget.elementRef.nativeElement;

        return config.useDashboardTimewindow === false &&
          config.timewindow &&
          element &&
          element.isConnected &&
          embeds.some(function (embed) {

            return embed.contains(element);

          });

      });

      if (members.length) {

        notify(
          watcher,
          windowOf(members[0].widget.config.timewindow)
        );

      }

    };

    api.watch = function (ctx, stateId, callback) {

      var watcher = {
        ctx: ctx,
        stateId: stateId,
        callback: callback
      };

      api.watchers.push(watcher);

      notify(watcher, windowFor('604800000'));

      api.schedule();

      return watcher;

    };

    api.own = function (
      ctx,
      name,
      options,
      active,
      callback
    ) {

      var keys = (options || [])
        .map(String)
        .filter(function (key) {

          return QUICK[key] || Number(key) > 0;

        });

      var watcher = {

        ctx: ctx,
        own: name,
        options: keys,
        active: String(active || keys[0]),
        callback: callback

      };

      api.watchers.push(watcher);

      notify(watcher, windowFor(watcher.active));

      api.schedule();

      return watcher;

    };

    var shared = function (ranged) {

      var groups = [];

      document.querySelectorAll('[data-tb-ai-time-range]')
        .forEach(function (marker) {

          var stateId =
            marker.getAttribute('data-tb-ai-time-range');

          var embeds = Array.prototype.filter.call(

            document.querySelectorAll('tb-dashboard-state'),

            function (embed) {

              return embed.getAttribute('stateId') === stateId;

            }

          );

          var members = ranged.filter(function (widget) {

            var element = widget.elementRef.nativeElement;

            return embeds.some(function (embed) {

              return embed.contains(element);

            });

          });

          groups.push({
            marker: marker,
            widgets: members
          });

        });

      return groups;

    };

    api.sync = function () {

      api.timer = null;

      document.querySelectorAll('.tb-ai-range--widget')
        .forEach(function (control) {

          if (!control.querySelector('tb-timewindow')) {
            control.remove();
          }

        });

      api.watchers.forEach(function (watcher) {

        if (watcher.own) {
          renderOwn(watcher);
        }

      });

      if (!rootView()) {
        return;
      }

      var ranged = widgets().filter(function (widget) {

        var element = widget.elementRef.nativeElement;

        return ranges(widget) &&
          element &&
          element.isConnected;

      });

      var grouped = [];

      shared(ranged).forEach(function (group) {

        var marker = group.marker;

        if (!group.widgets.length) {

          marker.querySelectorAll('.tb-ai-range__btn')
            .forEach(function (button) {

              button.remove();

            });

          marker.removeAttribute('data-key');

          return;

        }

        var options = [];

        group.widgets.forEach(function (widget) {

          grouped.push(widget);

          ranges(widget).forEach(function (key) {

            if (options.indexOf(key) < 0) {
              options.push(key);
            }

          });

        });

        options.sort(order);

        group.widgets.slice(1)
          .forEach(function (widget) {

            var anchor = anchorOf(widget);

            if (anchor) {
              hide(anchor);
            }

          });

        marker.classList.add('tb-ai-range');

        follow(marker, group.widgets);

        render(
          marker,
          group.widgets,
          options,
          anchorOf(group.widgets[0])
        );

      });

      ranged.forEach(function (widget) {

        remember(widget);

        if (grouped.indexOf(widget) >= 0) {
          return;
        }

        var anchor = anchorOf(widget);

        if (!anchor) {
          return;
        }

        var control = anchor.parentElement;

        if (
          !control ||
          !control.classList.contains('tb-ai-range--widget')
        ) {

          control = document.createElement('div');

          control.className =
            'tb-ai-range tb-ai-range--widget';

          anchor.insertAdjacentElement(
            'beforebegin',
            control
          );

        }

        render(
          control,
          [widget],
          ranges(widget),
          anchor
        );

      });

      api.watchers.forEach(function (watcher) {

        if (watcher.stateId) {
          followEmbedded(watcher);
        }

      });

    };

    api.schedule = function () {

      if (!api.timer) {

        api.timer = setTimeout(api.sync, 120);

      }

    };

    document.addEventListener('click', function (event) {

      if (
        event.target &&
        event.target.closest &&
        event.target.closest('.cdk-overlay-container')
      ) {

        setTimeout(api.schedule, 300);

      }

      var button =
        event.target &&
        event.target.closest &&
        event.target.closest('.tb-ai-range__btn');

      var control =
        button && button.closest('.tb-ai-range');

      if (control && control.tbAiOwnWatcher) {

        event.stopPropagation();

        var owner = control.tbAiOwnWatcher;

        owner.active = button.getAttribute('data-range');

        renderOwn(owner);

        notify(owner, windowFor(owner.active));

        return;

      }

      if (!control || !control.tbAiRangeWidgets) {
        return;
      }

      event.stopPropagation();

      var key = button.getAttribute('data-range');

      control.tbAiRangeWidgets.forEach(function (widget) {

        apply(widget, key);

      });

      if (control.hasAttribute('data-tb-ai-time-range')) {

        control.tbAiLeader = JSON.stringify(
          control.tbAiRangeWidgets[0].widget.config.timewindow ||
          {}
        );

      }

      api.sync();

    }, true);

    new MutationObserver(function (mutations) {

      for (var i = 0; i < mutations.length; i++) {

        var added = mutations[i].addedNodes;

        for (var j = 0; j < added.length; j++) {

          var node = added[j];

          if (
            node.nodeType === 1 &&
            (
              node.tagName === 'TB-TIMEWINDOW' ||
              node.querySelector('tb-timewindow') ||
              node.hasAttribute('data-tb-ai-time-range') ||
              node.querySelector('[data-tb-ai-time-range]') ||
              node.hasAttribute('data-tb-ai-time-range-own') ||
              node.querySelector('[data-tb-ai-time-range-own]') ||
              node.tagName === 'TB-DASHBOARD-STATE' ||
              node.querySelector('tb-dashboard-state')
            )
          ) {

            api.schedule();

            return;

          }

        }

      }

    }).observe(document.body, {
      childList: true,
      subtree: true
    });

  }

  api.contexts.push(ctx);

  if (typeof ctx.registerDestroyCallback === 'function') {

    ctx.registerDestroyCallback(function () {

      var index = api.contexts.indexOf(ctx);

      if (index >= 0) {

        api.contexts.splice(index, 1);

      }

      api.watchers = api.watchers.filter(function (watcher) {

        return watcher.ctx !== ctx;

      });

    });

  }

  api.schedule();

})(ctx);

/* =========================================================
   SECTION 02 — DASHBOARD INITIALIZATION
   ========================================================= */

const vm = this;

vm.ctx = ctx;

const CONFIG = {

  alias: 'Crate-01',

  // Raw reed-switch value meaning OPEN. Change to 0 only if verified
  // against Latest telemetry while physically opening and closing the lid.
  lidOpenValue: 1,

  staleAfterMs: 120000,

  futureToleranceMs: 5000,

  historySize: 30,

  eventLimit: 60,

  tickMs: 1000

};

const keys = [

  'cargoT',
  'insideT',
  'outsideT',
  'humidity',
  'shock',
  'lid',
  'seq',
  'flags',
  'lat',
  'lon'

];

/* SENSOR DEFINITIONS */

const defs = [

  {
    key: 'cargoT',
    label: 'Cargo temperature',
    icon: 'mdi:thermometer',
    color: '#38bdf8',
    unit: '°C',
    format: '1.1-1',
    min: -8,
    max: 24,
    limit: 8,
    limitLabel: 'MAX 8°C',
    caption: 'COLD CHAIN',
    meta: 'Cargo probe'
  },

  {
    key: 'insideT',
    label: 'Inside air',
    icon: 'mdi:home-thermometer-outline',
    color: '#818cf8',
    unit: '°C',
    format: '1.1-1',
    min: -20,
    max: 60,
    limit: null,
    caption: 'INTERNAL AIR',
    meta: 'DHT22'
  },

  {
    key: 'outsideT',
    label: 'Outside air',
    icon: 'mdi:sun-thermometer-outline',
    color: '#fb923c',
    unit: '°C',
    format: '1.1-1',
    min: -20,
    max: 60,
    limit: null,
    caption: 'AMBIENT AIR',
    meta: 'DS18B20'
  },

  {
    key: 'humidity',
    label: 'Relative humidity',
    icon: 'mdi:water-percent',
    color: '#22d3ee',
    unit: '%',
    format: '1.0-0',
    min: 0,
    max: 100,
    limit: 90,
    limitLabel: 'MAX 90%',
    caption: 'MOISTURE LEVEL',
    meta: 'Humidity sensor'
  },

  {
    key: 'shock',
    label: 'Shock / impact',
    icon: 'mdi:vibrate',
    color: '#fbbf24',
    unit: 'g',
    format: '1.1-1',
    min: 0,
    max: 5,
    limit: 2.5,
    limitLabel: 'ALERT ≥2.5g',
    caption: 'ACCELERATION',
    meta: 'Impact sensor'
  }

];

const feedbackKeys = [...new Set(Object.values(RPC).map(c => c.feedback).filter(Boolean))];
const cache = Object.create(null);

const histories = Object.create(null);

const started = Date.now();

let destroyed = false;

let refreshTimer = null;

let subId = null;

let creation = null;

let eventId = 0;

let lastSeq = null;

let lastSeqTs = null;

let breachStart = null;

let subscriptionError = false;

let active = null;

let activeTs = null;

let previousConnection = null;

const previousAlerts = Object.create(null);

vm.deviceName = '';

keys.forEach(key => {

  vm[key] = null;

  histories[key] = [];

});

vm.online = false;

vm.events = [];

vm.visibleEvents = [];

vm.eventFilter = 'all';

vm.eventFilters = [

  {
    key: 'all',
    label: 'All'
  },

  {
    key: 'critical',
    label: 'Critical'
  },

  {
    key: 'warning',
    label: 'Warnings'
  }

];

vm.packetCount = 0;

vm.sequenceGaps = 0;

vm.cargoAlert = false;

vm.shockAlert = false;

vm.lidBreach = false;

vm.lastUpdateText = 'Awaiting telemetry';

/* =========================================================
   SECTION 03 — TELEMETRY VALIDATION
   ========================================================= */

function numeric(value) {

  if (
    typeof value !== 'number' &&
    typeof value !== 'string'
  ) {

    return null;

  }

  if (
    typeof value === 'string' &&
    value.trim() === ''
  ) {

    return null;

  }

  const n = Number(value);

  return Number.isFinite(n)
    ? n
    : null;

}

// Normalize lid data once, for both live readings and historical charts.
// Internally: 1 = open, 0 = closed, null = unknown.
function parseLid(raw) {
  if (typeof raw === 'string') {
    const word = raw.trim().toLowerCase();
    if (word === 'open') return 1;
    if (word === 'closed') return 0;
    if (word === 'true') raw = 1;
    else if (word === 'false') raw = 0;
  } else if (typeof raw === 'boolean') {
    raw = Number(raw);
  }
  const n = numeric(raw);
  if ((n !== 0 && n !== 1) || ![0, 1].includes(CONFIG.lidOpenValue)) return null;
  return n === CONFIG.lidOpenValue ? 1 : 0;
}

function parseValue(key, raw) {

  if (key === 'lid') return parseLid(raw);
  const n = numeric(raw);

  if (n === null) {
    return null;
  }

  if (key === 'flags' || key === 'seq') {

    return Number.isSafeInteger(n) && n >= 0
      ? n
      : null;

  }

  if (key === 'humidity') {

    return n >= 0 && n <= 100
      ? n
      : null;

  }

  if (key === 'shock') {

    return n >= 0
      ? n
      : null;

  }

  if (key === 'lat') {

    return Math.abs(n) <= 90
      ? n
      : null;

  }

  if (key === 'lon') {

    return Math.abs(n) <= 180
      ? n
      : null;

  }

  return n;

}

function parseActive(value) {

  if (
    value === true ||
    value === 1 ||
    value === '1' ||
    value === 'true'
  ) {

    return true;

  }

  if (
    value === false ||
    value === 0 ||
    value === '0' ||
    value === 'false'
  ) {

    return false;

  }

  return null;

}

function validTs(raw, now) {

  const n = numeric(raw);

  return n !== null &&
    n > 0 &&
    n <= now + CONFIG.futureToleranceMs
    ? n
    : null;

}

/* =========================================================
   SECTION 04 — FORMATTING AND STATUS UTILITIES
   ========================================================= */

function duration(ms) {

  const sec = Math.floor(
    Math.max(0, ms) / 1000
  );

  if (sec < 60) {

    return sec + 's';

  }

  if (sec < 3600) {

    return Math.floor(sec / 60) +
      'm ' +
      sec % 60 +
      's';

  }

  if (sec < 86400) {

    return Math.floor(sec / 3600) +
      'h ' +
      Math.floor(sec % 3600 / 60) +
      'm';

  }

  return Math.floor(sec / 86400) +
    'd ' +
    Math.floor(sec % 86400 / 3600) +
    'h';

}

function age(ts, now) {

  return ts == null
    ? 'No reading'
    : duration(now - ts) + ' ago';

}

function pct(v, min, max) {

  return v === null
    ? 0
    : Math.max(
        0,
        Math.min(
          100,
          (v - min) / (max - min) * 100
        )
      );

}

function hex(v) {

  return v === null
    ? '—'
    : '0x' + v
      .toString(16)
      .toUpperCase()
      .padStart(2, '0');

}

function fresh(key, now) {

  const entry = cache[key];

  return !!entry &&
    entry.value !== null &&
    now - entry.ts <= CONFIG.staleAfterMs;

}

function live(key, now) {

  return vm.online && fresh(key, now);

}

/* =========================================================
   SECTION 05 — SECURITY ALERT CONDITIONS
   ========================================================= */

function alarm(key) {

  const v = vm[key];

  if (v === null) {
    return null;
  }

  if (key === 'cargoT') {
    return v > 8;
  }

  if (key === 'humidity') {
    return v > 90;
  }

  if (key === 'shock') {
    return v >= 2.5;
  }

  if (key === 'lid') {
    return v === 1;
  }

  if (key === 'flags') {
    return v > 0;
  }

  return null;

}

/* =========================================================
   SECTION 06 — LIVE SECURITY EVENT TIMELINE
   ========================================================= */

function filterEvents() {

  vm.visibleEvents = vm.events.filter(e =>

    vm.eventFilter === 'all' ||
    e.level === vm.eventFilter

  );

}

vm.setEventFilter = key => {

  if (!vm.eventFilters.some(f => f.key === key)) {

    return;

  }

  vm.eventFilter = key;

  filterEvents();

  if (!destroyed) {
    ctx.detectChanges();
  }

};

function addEvent(level, title, detail) {

  const icons = {

    critical: 'mdi:alert-octagon-outline',

    warning: 'mdi:alert-outline',

    success: 'mdi:check-circle-outline',

    info: 'mdi:information-outline'

  };

  vm.events = [

    {

      id: ++eventId,

      level: level,

      title: title,

      detail: detail,

      icon: icons[level] || icons.info,

      time: new Date().toLocaleTimeString(
        [],
        {
          hour12: false,
          hour: '2-digit',
          minute: '2-digit',
          second: '2-digit'
        }
      )

    },

    ...vm.events

  ].slice(0, CONFIG.eventLimit);

  filterEvents();

}

/* =========================================================
   SECTION 07 — REAL-TIME SENSOR SPARKLINES
   ========================================================= */

function spark(key) {

  const samples = histories[key];

  if (samples.length < 2) {

    return {

      samples: samples.length,

      points: '',

      area: ''

    };

  }

  const lo = Math.min(
    ...samples.map(s => s.value)
  );

  const hi = Math.max(
    ...samples.map(s => s.value)
  );

  const start = samples[0].ts;

  const end = samples[samples.length - 1].ts;

  const points = samples.map((s, i) => {

    const x = end > start

      ? (s.ts - start) / (end - start) * 180

      : i / (samples.length - 1) * 180;

    const y = hi === lo

      ? 18

      : 33 - (s.value - lo) / (hi - lo) * 30;

    return x.toFixed(2) + ',' + y.toFixed(2);

  }).join(' ');

  return {

    samples: samples.length,

    points: points,

    area: '0,36 ' + points + ' 180,36'

  };

}

/* =========================================================
   SECTION 08 — SECURITY EVENT DETECTION
   ========================================================= */

function updateAlertEvents(now) {

  const names = {

    cargoT: [
      'Cargo temperature breach',
      'Cargo temperature above 8°C'
    ],

    humidity: [
      'Humidity threshold exceeded',
      'Relative humidity above 90%'
    ],

    shock: [
      'High impact detected',
      'Shock at or above 2.5g'
    ],

    lid: [
      'Crate lid reported open',
      'Device reported an open lid according to the configured polarity'
    ],

    flags: [
      'Security flags reported',
      'Device event register is non-zero'
    ]

  };

  Object.keys(names).forEach(key => {

    if (!live(key, now)) {

      previousAlerts[key] = null;

      return;

    }

    const state = alarm(key);

    const prior = previousAlerts[key];

    if (state === true && prior !== true) {

      addEvent(

        key === 'humidity'
          ? 'warning'
          : 'critical',

        names[key][0],

        names[key][1]

      );

    } else if (state === false && prior === true) {

      addEvent(

        'success',

        names[key][0] + ' cleared',

        'A fresh reading no longer meets the alert condition'

      );

    }

    previousAlerts[key] = state;

  });

}

/* =========================================================
   SECTION 09 — DASHBOARD REFRESH ENGINE
   ========================================================= */

function refresh(now = Date.now()) {

  if (destroyed) {
    return;
  }

  const timestamps = keys

    .filter(k =>
      cache[k] &&
      cache[k].value !== null
    )

    .map(k => cache[k].ts);

  const lastTs = timestamps.length

    ? Math.max(...timestamps)

    : null;

  const recent =

    lastTs !== null &&

    now - lastTs <= CONFIG.staleAfterMs;

  vm.online =

    !subscriptionError &&

    active !== false &&

    recent;

  vm.connectionLabel = subscriptionError

    ? 'Subscription error'

    : active === false

      ? 'Device inactive'

      : lastTs === null

        ? 'Awaiting telemetry'

        : !recent

          ? 'Telemetry stale'

          : active === true

            ? 'Live sync'

            : 'Recent telemetry';

  vm.lastUpdateText = lastTs === null

    ? 'Awaiting telemetry'

    : age(lastTs, now);

  if (previousConnection !== vm.connectionLabel) {

    if (
      previousConnection !== null ||
      vm.online ||
      subscriptionError
    ) {

      addEvent(

        vm.online
          ? 'success'
          : subscriptionError
            ? 'warning'
            : 'info',

        vm.connectionLabel,

        'Dashboard connection state changed'

      );

    }

    previousConnection = vm.connectionLabel;

  }

  /* CURRENT ALERT FLAGS */

  vm.cargoAlert = alarm('cargoT') === true;

  vm.shockAlert = alarm('shock') === true;

  vm.lidBreach = alarm('lid') === true;

  const alertKeys = [

    'cargoT',
    'humidity',
    'shock',
    'lid',
    'flags'

  ];

  const reported = alertKeys.filter(k =>

    alarm(k) === true

  );

  const current = reported.filter(k =>

    live(k, now)

  );

  const staleAlerts =

    reported.length - current.length;

  vm.activeAlerts = current.length;

  vm.freshSensorCount = defs.filter(d =>

    live(d.key, now)

  ).length;

  const missing = alertKeys.filter(k =>

    !live(k, now)

  ).length;

  /* THREAT SEVERITY ENGINE */

  if (current.some(k => k !== 'humidity')) {

    vm.severity = 'critical';

    vm.severityLabel = 'Critical alert';

    vm.severityIcon = 'mdi:alert-octagon-outline';

    vm.severityDetail =

      current.length +

      ' current alert(s) reported' +

      (missing
        ? '; some data unavailable.'
        : '.');

  } else if (current.length || staleAlerts) {

    vm.severity = 'warning';

    vm.severityLabel = current.length

      ? 'Humidity warning'

      : 'Last-known alert';

    vm.severityIcon = 'mdi:alert-outline';

    vm.severityDetail = staleAlerts

      ? staleAlerts +
        ' prior alert(s) cannot be confirmed with fresh telemetry.'

      : 'Humidity exceeds 90% RH.';

  } else if (
    !vm.online ||
    missing ||
    vm.freshSensorCount < defs.length
  ) {

    vm.severity = 'unknown';

    vm.severityLabel = vm.online

      ? 'Monitoring incomplete'

      : 'Telemetry unavailable';

    vm.severityIcon = 'mdi:shield-outline';

    vm.severityDetail =

      'Current safety state cannot be established from available readings.';

  } else {

    vm.severity = 'normal';

    vm.severityLabel = 'No active alerts reported';

    vm.severityIcon = 'mdi:shield-check-outline';

    vm.severityDetail =

      'Fresh monitored values are within configured alert conditions.';

  }

  /* ENVIRONMENTAL SENSOR CARDS */

  vm.sensors = defs.map(d => {

    const v = vm[d.key];

    const isFresh = live(d.key, now);

    const alert = alarm(d.key) === true;

    return {

      ...d,

      value: v,

      fresh: isFresh,

      alert: alert,

      color: alert

        ? isFresh
          ? '#fb7185'
          : '#fbbf24'

        : d.color,

      status: v === null

        ? 'NO DATA'

        : !isFresh

          ? alert
            ? 'STALE ALERT'
            : 'STALE'

          : alert

            ? 'ALERT'

            : d.limit === null

              ? 'LIVE'

              : 'NORMAL',

      percent: pct(v, d.min, d.max),

      thresholdPercent: pct(
        d.limit,
        d.min,
        d.max
      ),

      age: age(cache[d.key]?.ts, now),

      ...spark(d.key)

    };

  });

  /* SECURITY VISUALIZATION CARDS */

  const colors = {

    critical: '#fb7185',

    warning: '#fbbf24',

    normal: '#34d399',

    neutral: '#94a3b8',

    purple: '#a78bfa'

  };

  function security(
    key,
    label,
    headerIcon,
    value,
    description,
    detailLabel,
    detail,
    icon,
    hasAlert
  ) {

    const isFresh = live(key, now);

    const tone = hasAlert

      ? isFresh
        ? 'critical'
        : 'warning'

      : !isFresh

        ? 'neutral'

        : key === 'seq'

          ? 'purple'

          : 'normal';

    return {

      key: key,

      label: label,

      headerIcon: headerIcon,

      value: value,

      description: description,

      detailLabel: detailLabel,

      detail: detail,

      icon: icon,

      fresh: isFresh,

      tone: tone,

      color: colors[tone]

    };

  }

  vm.securityCards = [

    security(

      'lid',

      'Physical security',

      'mdi:lock-outline',

      !live('lid', now)
        ? 'UNKNOWN'
        : vm.lidBreach
          ? 'OPEN'
          : 'CLOSED',

      vm.lid === null
        ? 'Awaiting valid reed switch telemetry'
        : live('lid', now)
          ? 'Current reported lid state · ' + age(cache.lid?.ts, now)
          : 'Last known: ' + (vm.lidBreach ? 'OPEN' : 'CLOSED') + ' · ' + age(cache.lid?.ts, now),

      'Raw reed switch',

      cache.lid?.raw == null
        ? '—'
        : String(cache.lid.raw) + ' (open bit: ' + CONFIG.lidOpenValue + ')',

      !live('lid', now)
        ? 'mdi:lock-question'
        : vm.lidBreach
          ? 'mdi:lock-open-alert'
          : 'mdi:lock-check',

      vm.lidBreach

    ),

    security(

      'seq',

      'Packet sequence',

      'mdi:link-variant',

      vm.seq === null
        ? '—'
        : '#' + vm.seq,

      live('seq', now)
        ? 'Latest sequence · not proof of integrity'
        : 'Sequence missing or stale',

      'Session observations',

      String(vm.packetCount),

      'mdi:link-variant',

      false

    ),

    security(

      'flags',

      'Security event flags',

      'mdi:shield-alert-outline',

      vm.flags === null
        ? 'UNKNOWN'
        : vm.flags > 0
          ? 'FLAGS SET'
          : 'NO FLAGS',

      live('flags', now)
        ? 'Device-reported register'
        : 'Register missing or stale',

      'Flag register',

      hex(vm.flags),

      vm.flags === null
        ? 'mdi:shield-outline'
        : vm.flags > 0
          ? 'mdi:shield-alert'
          : 'mdi:shield-check',

      vm.flags > 0

    )

  ];

  /* GPS TRACKING */

  vm.gpsValid =

    vm.lat !== null &&

    vm.lon !== null;

  vm.gpsFresh =

    vm.gpsValid &&

    live('lat', now) &&

    live('lon', now);

  /* OBSERVED TEMPERATURE BREACH DURATION */

  if (live('cargoT', now) && vm.cargoAlert) {

    if (breachStart === null) {

      breachStart = now;

    }

  } else {

    breachStart = null;

  }

  vm.breachDuration = breachStart !== null

    ? duration(now - breachStart)

    : live('cargoT', now)

      ? 'No current breach'

      : 'Unknown';

  vm.sessionDuration = duration(now - started);

  updateAlertEvents(now);
  refreshControls(now);
  ctx.detectChanges();

}

/* =========================================================
   SECTION 10 — TELEMETRY PROCESSING ENGINE
   ========================================================= */

function ingest(sub) {

  if (destroyed) {
    return;
  }

  const now = Date.now();

  subscriptionError = false;

  resolveTarget(sub);
  if (targetIssue) { subscriptionError = true; vm.historyMessage = targetIssue; refresh(now); return; }
  const newest = Object.create(null);

  for (const entry of sub.data || []) {

    const key =

      entry.dataKey &&

      entry.dataKey.name;

    if (
      entry.datasource &&
      entry.datasource.entityName
    ) {

      vm.deviceName = entry.datasource.entityName;

    }

    if (key !== 'active' && !keys.includes(key) && !feedbackKeys.includes(key)) {

      continue;

    }

    for (const pair of entry.data || []) {

      if (
        !Array.isArray(pair) ||
        pair.length < 2
      ) {

        continue;

      }

      const ts = validTs(pair[0], now);

      if (
        ts !== null &&
        (
          !newest[key] ||
          ts >= newest[key].ts
        )
      ) {

        newest[key] = {

          ts: ts,

          raw: pair[1]

        };

      }

    }

  }

  Object.keys(newest).forEach(key => {

    const entry = newest[key];

    if (key === 'active') {

      if (
        activeTs === null ||
        entry.ts >= activeTs
      ) {

        activeTs = entry.ts;

        active = parseActive(entry.raw);
        recordObserved('active', entry.ts, active === null ? null : Number(active));

      }

      return;

    }

    const prior = cache[key];

    if (prior && entry.ts < prior.ts) {

      return;

    }

    const value = feedbackKeys.includes(key) ? parseActive(entry.raw) : parseValue(key, entry.raw);

    if (
      prior &&
      entry.ts === prior.ts &&
      value === prior.value
    ) {

      if (key === 'lid') prior.raw = entry.raw;
      return;

    }

    cache[key] = {

      ts: entry.ts,

      value: value,
      raw: key === 'lid' ? entry.raw : undefined

    };

    vm[key] = value;
    recordObserved(key, entry.ts, value === null ? null : Number(value));

    /* RESET BREACH OBSERVATION AFTER DATA GAP */

    if (
      key === 'cargoT' &&
      prior &&
      entry.ts - prior.ts > CONFIG.staleAfterMs
    ) {

      breachStart = null;

    }

    /* SENSOR HISTORY COLLECTION */

    if (defs.some(d => d.key === key)) {

      const list = histories[key];

      if (
        list.length &&
        list[list.length - 1].ts === entry.ts
      ) {

        list.pop();

      }

      if (value !== null) {

        list.push({

          ts: entry.ts,

          value: value

        });

      }

      if (list.length > CONFIG.historySize) {

        list.splice(
          0,
          list.length - CONFIG.historySize
        );

      }

    }

    /* PACKET SEQUENCE MONITORING */

    if (
      key === 'seq' &&
      value !== null &&
      (
        lastSeqTs === null ||
        entry.ts > lastSeqTs
      )
    ) {

      if (
        lastSeq === null ||
        value !== lastSeq
      ) {

        vm.packetCount++;

        if (
          lastSeq !== null &&
          value > lastSeq + 1
        ) {

          const skip = value - lastSeq - 1;

          vm.sequenceGaps = Math.min(

            Number.MAX_SAFE_INTEGER,

            vm.sequenceGaps + skip

          );

          addEvent(

            'warning',

            'Forward sequence jump',

            lastSeq +
              ' → ' +
              value +
              '; ' +
              skip +
              ' sequence value(s) not observed'

          );

        } else if (
          lastSeq !== null &&
          value < lastSeq
        ) {

          addEvent(

            'warning',

            'Sequence decreased',

            lastSeq +
              ' → ' +
              value +
              '; possible reset, wrap or ordering change'

          );

        }

      }

      lastSeq = value;

      lastSeqTs = entry.ts;

    }

  });

  refresh(now);
  rebuildGraphs();
  maybeLoadHistory();
  ctx.detectChanges();

}

/* =========================================================
   SECTION 11 — ERROR HANDLING
   ========================================================= */

function fail(error) {

  if (destroyed) {
    return;
  }

  subscriptionError = true;

  addEvent(

    'warning',

    'Telemetry subscription error',

    'Check the Crate-01 alias and device connection.'

  );

  console.error(
    'Crate dashboard subscription error',
    error
  );

  refresh();

}

/* V4: real historical charts and explicit device controls.
   IMPORTANT: confirm firmware method names, parameters and feedback keys.
   Enable each actuator only after checking the firmware contract. */

const graphDefs = defs.map(d => ({ ...d, kind: 'line' })).concat([
  {key:'lid',label:'Crate lid history',unit:'',color:'#697b94',kind:'step',format:'1.0-0'},
  {key:'seq',label:'Packet sequence',unit:'',color:'#557b9c',kind:'line',format:'1.0-0'},
  {key:'flags',label:'Event flags',unit:'',color:'#a16b44',kind:'step',format:'1.0-0'},
  {key:'lat',label:'Latitude',unit:'°',color:'#47857c',kind:'line',format:'1.5-5'},
  {key:'lon',label:'Longitude',unit:'°',color:'#6c78a3',kind:'line',format:'1.5-5'},
  {key:'active',label:'Device active attribute',unit:'',color:'#47857c',kind:'step',format:'1.0-0',sessionOnly:true},
  {key:RPC.buzzer.feedback,label:'Buzzer state',unit:'',color:'#a16b44',kind:'step',format:'1.0-0',optional:true},
  {key:RPC.fan.feedback,label:'Fan state',unit:'',color:'#47857c',kind:'step',format:'1.0-0',optional:true}
]);
const graphKeys = [...new Set(keys.concat(feedbackKeys))];
const MAX_POINTS = 1000;
const RANGE_MS = {'1h':3600000,'24h':86400000,'7d':604800000};
const observed = Object.create(null);
let serverHistory = Object.create(null);
let targetId = null, targetIssue = '', historySub = null, historyBusy = false;
let lastHistoryRequest = 0, historyGeneration = 0;
let historyTimer = null;
const pendingRpc = new Map();
const attempted = Object.create(null);
vm.graphRange = '7d';
vm.graphRanges = ['1h','24h','7d'];
vm.graphs = [];
vm.historyMessage = 'Waiting for the device connection…';
vm.historyLoading = false;
vm.showLegacy = true;
vm.toggleLegacy = () => { vm.showLegacy = !vm.showLegacy; ctx.detectChanges(); };
vm.controls = [];
vm.controlHint = 'Manual commands must be supported by device firmware. Automatic safety logic remains the responsibility of the device.';

function resolveTarget(sub) {
  const devices = new Set();
  let nonDevice = false;
  for (const entry of (sub.data || [])) {
    const ds = entry.datasource || {};
    const raw = ds.entityId;
    const type = ds.entityType || (raw && raw.entityType);
    const id = typeof raw === 'string' ? raw : raw && raw.id;
    if (id && type === 'DEVICE') devices.add(id);
    else if (id && type && type !== 'DEVICE') nonDevice = true;
  }
  if (devices.size !== 1 || nonDevice) {
    if (devices.size > 1 || nonDevice) {
      targetIssue = 'Alias must resolve to exactly one device.';
      if (targetId) { targetId = null; ++historyGeneration; historySub?.unsubscribe(); historyBusy = false; vm.historyLoading = false; serverHistory = Object.create(null); }
    }
    return;
  }
  const id = [...devices][0];
  if (!/^[0-9a-f-]{36}$/i.test(id)) return;
  if (targetId && targetId !== id) {
    // Never transfer live values or control commands to a different physical crate.
    targetIssue = 'Alias changed. Reload the dashboard before controlling the new device.';
    targetId = null;
    ++historyGeneration; historySub?.unsubscribe(); historyBusy = false; vm.historyLoading = false;
    serverHistory = Object.create(null);
    return;
  }
  if (targetIssue) return;
  if (!targetId) { targetId = id; lastHistoryRequest = 0; }
}

function recordObserved(key, ts, value) {
  if (value === null || !Number.isFinite(value)) return;
  const list = observed[key] || (observed[key] = []);
  if (list.length && list[list.length-1].ts === ts) list.pop();
  list.push({ts, value});
  if (list.length > MAX_POINTS) list.splice(0, list.length - MAX_POINTS);
}
function graphValue(key, raw) {
  if (feedbackKeys.includes(key)) {
    const v = parseActive(raw); return v === null ? null : Number(v);
  }
  return parseValue(key, raw);
}
// V4.1: load history directly through the same entity alias as live telemetry.
// No dependency on the latest subscription returning a device UUID.
function loadHistory() {
  if (destroyed || targetIssue || historyBusy) return;
  lastHistoryRequest = Date.now();
  const generation = ++historyGeneration;
  historySub?.unsubscribe();
  historyBusy = true; vm.historyLoading = true;
  const end = Date.now(), begin = end - RANGE_MS[vm.graphRange];
  let subscriptionId = null, creationSub = null, cancelled = false, timeout = null;
  const current = () => !destroyed && !cancelled && generation === historyGeneration;
  const cleanup = () => {
    cancelled = true; clearTimeout(timeout);
    if (subscriptionId != null) ctx.subscriptionApi.removeSubscription(subscriptionId);
    creationSub?.unsubscribe();
  };
  historySub = {unsubscribe: cleanup};
  const finish = (message) => {
    if (!current()) return;
    clearTimeout(timeout); historyBusy = false; vm.historyLoading = false;
    vm.historyMessage = message; rebuildGraphs(); ctx.detectChanges();
  };
  const failHistory = (error) => {
    if (!current()) return;
    console.warn('Crate history subscription:', error);
    finish('History request failed. Check Crate-01 alias, device permissions and connection.');
    cleanup();
  };
  const receive = sub => {
    if (!current()) return;
    const rows = sub.data || [];
    const identities = new Set();
    let wrongType = false;
    for (const row of rows) {
      const ds = row.datasource || {}, raw = ds.entityId;
      const id = typeof raw === 'string' ? raw : raw?.id;
      const type = ds.entityType || raw?.entityType;
      if (type && type !== 'DEVICE') wrongType = true;
      if (id || ds.entityName) identities.add(id || ds.entityName);
      if (targetId && id && targetId !== id) wrongType = true;
    }
    if (wrongType || identities.size > 1) {
      failHistory('Alias must identify one crate device'); return;
    }
    const next = Object.create(null);
    graphKeys.forEach(k => next[k] = []);
    for (const row of rows) {
      const key = row.dataKey?.name;
      if (!graphKeys.includes(key)) continue;
      for (const pair of row.data || []) {
        if (!Array.isArray(pair)) continue;
        const ts = validTs(pair[0], end), value = graphValue(key, pair[1]);
        if (ts !== null && ts >= begin && ts <= end && value !== null) next[key].push({ts,value});
      }
    }
    let count = 0;
    graphKeys.forEach(key => {
      next[key] = [...new Map(next[key].map(p => [p.ts,p])).values()].sort((a,b)=>a.ts-b.ts).slice(-MAX_POINTS);
      count += next[key].length;
    });
    serverHistory = next;
    finish(count ? 'Stored readings received (' + count + ' total); up to 1,000 per field. Refreshed every minute.' : 'No stored readings returned for this range. Check Latest telemetry in Crate-01 and try a wider range.');
  };
  try {
    const aliasId = ctx.aliasController.getEntityAliasId(CONFIG.alias);
    if (!aliasId) throw new Error('Entity alias not found: ' + CONFIG.alias);
    timeout = setTimeout(() => failHistory('No history response within 30 seconds'), 30000);
    creationSub = ctx.subscriptionApi.createSubscription({
      type: 'timeseries', useDashboardTimewindow: false,
      timeWindowConfig: {selectedTab: 1, history: {historyType: 1, fixedTimewindow: {startTimeMs: begin, endTimeMs: end}}, aggregation: {type:'NONE', limit:MAX_POINTS}},
      datasources: [{type:'entity', entityAliasId:aliasId, dataKeys:graphKeys.map(name=>({type:'timeseries',name,settings:{}}))}],
      callbacks: {onDataUpdated: receive, onDataUpdateError: (sub,error)=>failHistory(error)}
    }, true).subscribe(sub => {
      if (!current()) { if (sub?.id != null) ctx.subscriptionApi.removeSubscription(sub.id); return; }
      subscriptionId = sub?.id;
      // Initial snapshot may already be available when the subscription is emitted.
      if (sub?.data?.some(row => row.data?.length)) receive(sub);
    }, failHistory);
    if (cancelled) creationSub?.unsubscribe();
  } catch(error) { failHistory(error); }
}
function maybeLoadHistory() {
  if (targetIssue) { vm.historyMessage = targetIssue; return; }
  if (Date.now() - lastHistoryRequest >= 60000) loadHistory();
}
vm.setGraphRange = range => {
  if (!RANGE_MS[range] || range === vm.graphRange) return;
  ++historyGeneration; historySub?.unsubscribe(); historyBusy = false; vm.historyLoading = false;
  serverHistory = Object.create(null); vm.graphRange = range;
  vm.historyMessage = targetIssue || 'Loading stored readings…';
  rebuildGraphs(); loadHistory(); ctx.detectChanges();
};
vm.refreshHistory = () => { loadHistory(); ctx.detectChanges(); };

function chartLabel(n, key) {
  if ((['lid','active'].concat(feedbackKeys)).includes(key)) {
    return n === 0 ? (key === 'lid' ? 'Closed' : key === 'active' ? 'Inactive' : 'Off') : n === 1 ? (key === 'lid' ? 'Open' : key === 'active' ? 'Active' : 'On') : '';
  }
  if (['lat','lon'].includes(key)) return n.toFixed(5);
  if (['seq','flags'].includes(key)) return String(Math.round(n));
  return Number(n.toPrecision(4)).toString();
}
function rebuildGraphs() {
  const end = Date.now(), begin = end - RANGE_MS[vm.graphRange];
  const x0 = 68, x1 = 468, y0 = 14, y1 = 142;
  vm.graphs = graphDefs.filter(d => d.key && (!d.optional || (serverHistory[d.key] || []).length || (observed[d.key] || []).length)).map(d => {
    const all = new Map();
    (serverHistory[d.key] || []).concat(observed[d.key] || []).forEach(s => {
      if (s.ts >= begin && s.ts <= end) all.set(s.ts,s.value);
    });
    const data = [...all].map(([ts,value])=>({ts,value})).sort((a,b)=>a.ts-b.ts).slice(-MAX_POINTS);
    const binary = (['lid','active'].concat(feedbackKeys)).includes(d.key);
    const values = data.map(s=>s.value);
    if (d.limit != null) values.push(d.limit);
    let low = values.length ? Math.min(...values) : 0, high = values.length ? Math.max(...values) : 1;
    if (binary) {low=0;high=1;} else if (high===low) {const pad=['lat','lon'].includes(d.key)?0.0001:Math.max(Math.abs(low)*.02,1);low-=pad;high+=pad;} else {const pad=(high-low)*.08; low-=pad; high+=pad;}
    if (d.key==='humidity') {low=Math.max(0,low);high=Math.min(100,high);}
    if (['seq','flags','shock'].includes(d.key)) low=Math.max(0,low);
    if (['seq','flags'].includes(d.key)) {low=Math.floor(low);high=Math.ceil(high);}
    if (high<=low) high=low+1;
    const x = ts => x0+(ts-begin)/(end-begin)*(x1-x0), y = n => y1-(n-low)/(high-low)*(y1-y0);
    const fmt = n => n.toFixed(2);
    let path = ''; const dots=[];
    const gaps = data.slice(1).map((s,i)=>s.ts-data[i].ts).sort((a,b)=>a-b);
    const median = gaps.length ? gaps[Math.floor(gaps.length/2)] : 0;
    const gapLimit = Math.max(CONFIG.staleAfterMs, Math.min(3600000, median*5));
    data.forEach((s,i)=>{
      const a=fmt(x(s.ts)), b=fmt(y(s.value)); const prev=data[i-1];
      const broken=!prev || s.ts-prev.ts>gapLimit || (d.sessionOnly && d.kind==='step');
      if (broken) path += `M${a},${b} `;
      else if (d.kind==='step') path += `H${a} V${b} `;
      else path += `L${a},${b} `;
      if (data.length<80 || broken || i===data.length-1 || data[i+1].ts-s.ts>gapLimit) dots.push({x:a,y:b});
    });
    const axisValues=binary?[0,1]:[low,(low+high)/2,high];
    const timeTicks=[0,.5,1].map(f=>({x:x0+(x1-x0)*f,label:new Date(begin+(end-begin)*f).toLocaleString([],vm.graphRange==='7d'?{month:'short',day:'numeric'}:{hour:'2-digit',minute:'2-digit',...(vm.graphRange==='24h'?{day:'numeric',month:'short'}:{})})}));
    return {...d, color: ({cargoT:'#347e83',insideT:'#627fa7',outsideT:'#ae7955',humidity:'#4c8b9d',shock:'#a2793b'}[d.key] || d.color), count:data.length, path,dots, ticks:axisValues.map(n=>({y:y(n),label:chartLabel(n,d.key)})), timeTicks, limitY:d.limit!=null?y(d.limit):null, latest:data.length?data[data.length-1].value:null, latestText:data.length?chartLabel(data[data.length-1].value,d.key):'—', limited:all.size>=MAX_POINTS || (serverHistory[d.key]||[]).length>=MAX_POINTS};
  });
}

function refreshControls(now) {
  vm.controls = ['buzzer','fan'].map(key => {
    const config=RPC[key], state=cache[config.feedback];
    const confirmed=!!state && state.value!==null && now-state.ts<=CONFIG.staleAfterMs && vm.online && !!targetId && !targetIssue;
    const last=attempted[key];
    return {key,label:key==='fan'?'Cooling fan':'Buzzer',icon:key==='fan'?'mdi:fan':'mdi:bell-outline',
      state:confirmed?(state.value?'On':'Off'):'Unknown', confirmed,
      busy:pendingRpc.has(key), ready:config.enabled && !!targetId && !targetIssue && vm.online && typeof ctx.http?.post === 'function' && !pendingRpc.has(key),
      message:targetIssue || (!config.enabled?'Firmware setup required':!targetId?'Waiting for device ID':!vm.online?'Device offline or telemetry stale':last?.message || 'Ready for manual command')};
  });
}
vm.sendActuator = (key,on) => {
  const config=RPC[key];
  if (!config || !config.enabled || typeof on!=='boolean' || !targetId || targetIssue || !vm.online || pendingRpc.has(key) || destroyed) return;
  if (typeof ctx.http?.post !== 'function') return;
  const request={method:config.method,params:config.params(on),timeout:10000,persistent:false};
  const marker={sub:null}; pendingRpc.set(key,marker);
  attempted[key]={message:'Sending '+(on?'enable':'disable')+' command…'};
  refreshControls(Date.now()); ctx.detectChanges();
  const done = (level,message) => {
    if (destroyed || pendingRpc.get(key)!==marker) return;
    pendingRpc.delete(key); attempted[key]={message};
    addEvent(level,(key==='fan'?'Fan':'Buzzer')+' command',message);
    refreshControls(Date.now()); ctx.detectChanges();
  };
  try {
    marker.sub=ctx.http.post('/api/rpc/twoway/'+encodeURIComponent(targetId),request).subscribe({
      next:reply=>{
        if (reply===false || reply?.success===false || reply?.error || reply?.ok===false) done('warning','Device rejected the command. Check firmware.');
        else done('info','Device replied to '+(on?'enable':'disable')+' command. Check reported hardware state.');
      },
      error:e=>done('warning',e?.status===504?'Device response timed out; hardware state unknown.':'Command failed; check permissions and firmware.'),
      complete:()=>done('info','Request completed; hardware state not confirmed.')
    });
  } catch(e) {done('warning','Unable to send command; hardware state unknown.');}
};
rebuildGraphs(); refreshControls(Date.now());
historyTimer=setInterval(()=>{ if(!destroyed){maybeLoadHistory();rebuildGraphs();ctx.detectChanges();}},15000);
ctx.registerDestroyCallback(()=>{clearInterval(historyTimer);++historyGeneration;historySub?.unsubscribe();pendingRpc.forEach(r=>r.sub?.unsubscribe());pendingRpc.clear();});

/* Embedded native widgets: use a scoped LIGHT palette, not the previous dark filters. */
const nativeStyle = document.createElement('style');
const embedRoot = '.crate-page .crate-embed-wrapper tb-dashboard-state';
nativeStyle.textContent = `
${embedRoot} {color-scheme:light; color:#26343a; --tb-ai-text:#26343a; --tb-ai-text-secondary:#66777d; --tb-ai-surface:#fff; --tb-ai-border:#e2e7e8; --tb-ai-card-title-color:#26343a; --tb-ai-table-cell-color:#26343a; --tb-ai-table-header-color:#58696f; --mat-table-background-color:#fff; --mat-table-row-item-label-text-color:#26343a; --mat-table-header-headline-color:#58696f; --mat-paginator-container-background-color:#fff; --mat-paginator-container-text-color:#58696f;}
${embedRoot} :is(.tb-widget,.tb-time-series-chart-panel,.tb-map-panel,.tb-alarm-table-panel,.tb-alarms-table-panel,.tb-widget-title-row,.mat-mdc-card,.mat-mdc-table,.mat-mdc-paginator) {background-color:#fff !important;color:#26343a !important;}
${embedRoot} :is(.tb-widget-title,.tb-widget-title-text,.tb-widget-title span,.mat-mdc-header-cell,th) {color:#26343a !important;}
${embedRoot} :is(.mat-mdc-cell,.mat-cell,td):not([class*="column-severity" i]) {color:#26343a !important;}
${embedRoot} :is(.leaflet-tile-pane,.maplibregl-canvas,.mapboxgl-canvas,.tb-time-series-chart-shape) {filter:none !important;}
`;
document.head.appendChild(nativeStyle);
ctx.registerDestroyCallback(()=>nativeStyle.remove());

/* =========================================================
   SECTION 12 — LIVE THINGSBOARD SUBSCRIPTION
   ========================================================= */

addEvent(

  'info',

  'Dashboard session opened',

  'Waiting for device telemetry'

);

refresh();

refreshTimer = setInterval(

  () => refresh(),

  CONFIG.tickMs

);

try {

  const aliasId = ctx.aliasController
    .getEntityAliasId(CONFIG.alias);

  if (!aliasId) {

    throw new Error(

      'Entity alias not found: ' +

      CONFIG.alias

    );

  }

  creation = ctx.subscriptionApi.createSubscription(

    {

      type: 'latest',

      datasources: [

        {

          type: 'entity',

          entityAliasId: aliasId,

          dataKeys: [

            {

              type: 'attribute',

              name: 'active',

              settings: {}

            },

            ...keys.concat(feedbackKeys).map(name => ({

              type: 'timeseries',

              name: name,

              settings: {}

            }))

          ]

        }

      ],

      callbacks: {

        onDataUpdated: ingest,
        onDataUpdateError: (sub, error) => fail(error)

      }

    },

    true

  ).subscribe(

    s => {

      if (destroyed) {

        if (s && s.id != null) {

          ctx.subscriptionApi.removeSubscription(s.id);

        }

        return;

      }

      subId = s && s.id;

    },

    fail

  );

} catch (error) {

  fail(error);

}

/* =========================================================
   SECTION 13 — SUBSCRIPTION CLEANUP
   ========================================================= */

ctx.registerDestroyCallback(() => {

  destroyed = true;

  if (refreshTimer !== null) {

    clearInterval(refreshTimer);

  }

  if (subId != null) {

    ctx.subscriptionApi.removeSubscription(subId);

  }

  if (
    creation &&
    typeof creation.unsubscribe === 'function'
  ) {

    creation.unsubscribe();

  }

});


// Start stored history independently of live telemetry.
loadHistory();

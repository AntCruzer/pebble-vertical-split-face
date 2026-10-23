/*
 * Optional phone-battery bridge for experimental Pebble mobile-app plugins.
 * Requires mobile app >= 1.14 with "Use experimental plugins" enabled.
 * Older app versions simply show '--' as phone battery; no fabricated data.
 * Phone connection status is determined directly by the watch's C code.
 *
 * The plugin feature and phone/phone_state property schema are experimental.
 * Detect likely battery properties defensively, and log unrecognized shapes.
 */
(function () {
  'use strict';

  var lastSentPercent = -1;
  var lastSentCharging = -1;
  var lastSentAt = 0;

  function numericValue(prop) {
    if (typeof prop === 'number') return prop;
    if (prop && prop.numericValue && typeof prop.numericValue.value === 'number') {
      return prop.numericValue.value;
    }
    if (prop && prop.shortText && typeof prop.shortText.text === 'string') {
      var match = /^\s*(\d{1,3})%\s*$/.exec(prop.shortText.text);
      if (match) return Number(match[1]);
    }
    return null;
  }

  function booleanValue(prop) {
    if (typeof prop === 'boolean') return prop;
    if (prop && prop.boolean && typeof prop.boolean.value === 'boolean') {
      return prop.boolean.value;
    }
    return null;
  }

  function handleState(envelope) {
    if (!envelope || !envelope.instances || !envelope.instances.length) return;
    var props = envelope.instances[0].properties || {};
    var keys = Object.keys(props);
    var percent = null;
    var charging = null;

    for (var i = 0; i < keys.length; ++i) {
      var key = keys[i];
      var normalized = key.toLowerCase();
      if ((normalized.indexOf('batt') >= 0 || normalized.indexOf('charge') >= 0) &&
          (normalized.indexOf('level') >= 0 ||
           normalized.indexOf('percent') >= 0 ||
           normalized === 'battery')) {
        var candidate = numericValue(props[key]);
        if (candidate !== null && candidate >= 0 && candidate <= 100) {
          percent = Math.round(candidate);
        }
      }
      if ((normalized.indexOf('charging') >= 0 || normalized === 'plugged') &&
          charging === null) {
        charging = booleanValue(props[key]);
      }
    }

    if (percent === null) {
      console.log('No phone battery percentage in phone/phone_state: ' + keys.join(', '));
      return;
    }
    var chargeInt = charging === null ? 0 : (charging ? 1 : 0);
    // Periodically resend unchanged values in case the watch reconnects.
    if (percent === lastSentPercent && chargeInt === lastSentCharging &&
        Date.now() - lastSentAt < 120000) return;

    Pebble.sendAppMessage({PhoneBattery: percent, PhoneCharging: chargeInt},
      function () {
        lastSentPercent = percent;
        lastSentCharging = chargeInt;
        lastSentAt = Date.now();
      },
      function (e) { console.log('Phone battery AppMessage failed: ' + JSON.stringify(e)); });
  }

  Pebble.addEventListener('ready', function () {
    if (typeof Pebble.subscribeToSource !== 'function') {
      console.log('Experimental plugin API unavailable. Phone battery will show --.');
      return;
    }
    try {
      Pebble.subscribeToSource({
        category: 'phone',
        item: 'phone_state',
        onData: handleState,
        onError: function (err) {
          console.log('phone/phone_state unavailable: ' + JSON.stringify(err));
        }
      });
    } catch (err) {
      console.log('Could not subscribe to phone state: ' + String(err));
    }
  });
})();

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <PubSubClient.h>

// Read settings from config.h
#include "config.h"

#ifdef DEBUG
#define DEBUG_PRINT(x) Serial.print(x)
#define DEBUG_PRINTLN(x) Serial.println(x)
#else
#define DEBUG_PRINT(x)
#define DEBUG_PRINTLN(x)
#endif

// Defaults for settings that older config.h files do not have yet
#ifndef MQTT_RECONNECT_INTERVAL
#define MQTT_RECONNECT_INTERVAL 5000
#endif
#ifndef MQTT_WIFI_RESET_AFTER
#define MQTT_WIFI_RESET_AFTER 300000
#endif
#ifndef MQTT_RESTART_AFTER
#define MQTT_RESTART_AFTER 900000
#endif
#ifndef STATE_RESTORE_TIMEOUT
#define STATE_RESTORE_TIMEOUT 3000
#endif

// Topic prefix. Kept with the leading slash so existing automations keep
// working.
#define TOPIC_PREFIX "/d1singleled/"

WiFiClient espClient;
PubSubClient mqttClient(espClient);

// MQTT topics, built once in setup(). The MAC is 17 characters, the longest
// topic ("/d1singleled/discovery/" + MAC) is 40 characters plus terminator.
char clientMac[18];
char clientId[32];
char topicAll[32];
char topicPrivate[48];
char topicState[48];
char topicDiscovery[48];
char topicLastWill[48];

// Variable to store Wifi retries (required to catch some problems when i.e. the
// wifi ap mac address changes)
uint8_t wifiConnectionRetries = 0;

// State
bool ledState = false;       // what the output is currently set to
bool statePublished = false; // current state was sent to the state topic
bool initialPublish = false; // discovery message was sent
bool stateRestored = false;  // retained state was applied (or timed out)
unsigned long mqttConnectedAt = 0;
unsigned long lastMqttReconnectAttempt = 0;
unsigned long mqttDownSince = 0; // 0 = MQTT is connected
bool wifiResetDone = false;

// Switch the output. Only touches the pin when the state really changes, so
// repeated commands or reconnects never make the relay click.
void setLed(bool on)
{
  if (on == ledState)
  {
    return;
  }
  ledState = on;
  digitalWrite(LED_PIN, on ? HIGH : LOW);
  statePublished = false;
  DEBUG_PRINT("LED switched ");
  DEBUG_PRINTLN(on ? "on" : "off");
}

// Drop the TCP connection without sending an MQTT DISCONNECT, so the broker
// publishes the last will and the main loop performs a clean reconnect.
void mqttDropConnection()
{
  DEBUG_PRINTLN("Dropping MQTT connection to force a clean reconnect");
  espClient.stop();
}

// Publish wrapper: PubSubClient does not close the socket when a write is only
// partially sent. The half-written packet corrupts the stream (broker logs
// "malformed packet" and kicks us), so drop the connection ourselves.
bool mqttPublish(const char *topic, const char *payload, bool retained)
{
  if (mqttClient.publish(topic, payload, retained))
  {
    return true;
  }
  mqttDropConnection();
  return false;
}

bool mqttReconnect()
{
  DEBUG_PRINT("Attempting MQTT connection...");

  if (!mqttClient.connect(clientId, MQTT_USERNAME, MQTT_PASSWORD, topicLastWill,
                          1, true, clientMac))
  {
    DEBUG_PRINT("failed, rc=");
    DEBUG_PRINTLN(mqttClient.state());
    return false;
  }
  DEBUG_PRINTLN("connected");

  // Clear the last will and subscribe to the control topics. If the state was
  // not restored yet (first connection after boot), also listen to our own
  // retained state topic once.
  if (!mqttPublish(topicLastWill, "", true) ||
      !mqttClient.subscribe(topicAll, 1) ||
      !mqttClient.subscribe(topicPrivate, 1) ||
      (!stateRestored && !mqttClient.subscribe(topicState, 1)))
  {
    DEBUG_PRINTLN("Post-connect setup failed");
    mqttDropConnection();
    return false;
  }

  // The broker may have published our last will, so announce ourselves again
  initialPublish = false;
  statePublished = false;
  mqttConnectedAt = millis();
  return true;
}

// connect to wifi
bool wifiConnect()
{
  // testing http://blog.flynnmetrics.com/uncategorized/esp8266-exception-3/
  WiFi.persistent(false);
  WiFi.disconnect(true);

  wifiConnectionRetries += 1;
  int retryCounter = CONNECT_TIMEOUT * 1000;
  WiFi.setSleepMode(WIFI_NONE_SLEEP);
  WiFi.mode(WIFI_STA); //  Force the ESP into client-only mode
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  delay(1);
  DEBUG_PRINT("My Mac: ");
  DEBUG_PRINTLN(clientMac);
  DEBUG_PRINT("Reconnecting to Wifi ");
  DEBUG_PRINT(wifiConnectionRetries);
  DEBUG_PRINT("/20 ");
  while (WiFi.status() != WL_CONNECTED)
  {
    retryCounter--;
    if (retryCounter <= 0)
    {
      DEBUG_PRINTLN(" timeout reached!");
      if (wifiConnectionRetries > 19)
      {
        DEBUG_PRINTLN(
            "Wifi connection not sucessful after 20 tries. Resetting ESP8266!");
        ESP.restart();
      }
      return false;
    }
    delay(1);
    if (retryCounter % 500 == 0)
    {
      DEBUG_PRINT(".");
    }
  }
  DEBUG_PRINT(" done, got IP: ");
  DEBUG_PRINTLN(WiFi.localIP().toString());
  wifiConnectionRetries = 0;
  return true;
}

void mqttCallback(char *topic, byte *payload, unsigned int length)
{
  // payload is not null terminated and may fill the whole buffer, so don't
  // write a terminator into it
  String s;
  s.concat((const char *)payload, length);
  s.trim();

  DEBUG_PRINT("Message arrived: Topic [");
  DEBUG_PRINT(topic);
  DEBUG_PRINT("] | Data [");
  DEBUG_PRINT(s);
  DEBUG_PRINTLN("]");

  bool isOn = s.equalsIgnoreCase("on");
  bool isOff = s.equalsIgnoreCase("off");

  if (strcmp(topic, topicState) == 0)
  {
    // Our own retained state from before a reboot. Apply it once, then stop
    // listening so our own state updates are not echoed back.
    if (!stateRestored)
    {
      if (isOn || isOff)
      {
        DEBUG_PRINTLN("Restoring retained state");
        setLed(isOn);
      }
      stateRestored = true;
      mqttClient.unsubscribe(topicState);
      statePublished = false;
    }
    return;
  }

  if (isOn)
  {
    DEBUG_PRINTLN("MQTT requests enable the LED");
    setLed(true);
  }
  else if (isOff)
  {
    DEBUG_PRINTLN("MQTT requests disable the LED");
    setLed(false);
  }
  else
  {
    DEBUG_PRINTLN("Unknown request");
  }

  // A real command always wins over a retained state that might still arrive
  if (!stateRestored && (isOn || isOff))
  {
    stateRestored = true;
    mqttClient.unsubscribe(topicState);
  }
  // Confirm the command even if the state did not change
  statePublished = false;
}

void setup()
{
  // Set the output first so it is defined while WiFi connects. D8 (GPIO15)
  // must be LOW at boot anyway.
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

#ifdef DEBUG
  Serial.begin(SERIAL_BAUD); // initialize serial connection
  // delay for the serial monitor to start
  delay(3000);
#endif

#ifndef RESTORE_STATE
  // Nothing to restore, start with the output off
  stateRestored = true;
#endif

  // Build all topics once
  String mac = WiFi.macAddress();
  snprintf(clientMac, sizeof(clientMac), "%s", mac.c_str());
  snprintf(clientId, sizeof(clientId), "D1SINGLELED-%s", clientMac);
  snprintf(topicAll, sizeof(topicAll), TOPIC_PREFIX "all");
  snprintf(topicPrivate, sizeof(topicPrivate), TOPIC_PREFIX "%s", clientMac);
  snprintf(topicState, sizeof(topicState), TOPIC_PREFIX "state/%s", clientMac);
  snprintf(topicDiscovery, sizeof(topicDiscovery), TOPIC_PREFIX "discovery/%s",
           clientMac);
  snprintf(topicLastWill, sizeof(topicLastWill), TOPIC_PREFIX "lastwill/%s",
           clientMac);

  // Start the Pub/Sub client
  mqttClient.setServer(MQTT_SERVER, MQTT_SERVERPORT);
  mqttClient.setCallback(mqttCallback);
  mqttClient.setKeepAlive(60);

  // initial delay to let millis not be 0
  delay(1);

  // initial wifi connect
  wifiConnect();
}

void loop()
{
  // Check if the wifi is connected
  if (WiFi.status() != WL_CONNECTED)
  {
    DEBUG_PRINTLN("Calling wifiConnect() as it seems to be required");
    wifiConnect();
  }

  if (WiFi.status() == WL_CONNECTED && !mqttClient.connected())
  {
    unsigned long now = millis();
    if (mqttDownSince == 0)
    {
      mqttDownSince = now;
      wifiResetDone = false;
    }

    // Only attempt MQTT reconnection every few seconds to prevent rapid
    // reconnect loops
    if (now - lastMqttReconnectAttempt >= MQTT_RECONNECT_INTERVAL)
    {
      lastMqttReconnectAttempt = now;
      DEBUG_PRINTLN("MQTT is not connected, let's try to reconnect");

      if (mqttReconnect())
      {
        DEBUG_PRINTLN("MQTT successfully reconnected");
        mqttDownSince = 0;
      }
      else if (now - mqttDownSince >= MQTT_RESTART_AFTER)
      {
        // Last resort. Restarting switches the output off until the state is
        // restored, so this is kept rare.
        DEBUG_PRINTLN("No MQTT connection for too long. Restarting ESP8266!");
        ESP.restart();
      }
      else if (!wifiResetDone && now - mqttDownSince >= MQTT_WIFI_RESET_AFTER)
      {
        DEBUG_PRINTLN("No MQTT connection for a while, forcing WiFi reconnect");
        wifiResetDone = true;
        wifiConnect();
      }
    }
  }

  if (mqttClient.connected())
  {
    // If no retained state arrives shortly after the first connection, there
    // is nothing to restore
    if (!stateRestored && millis() - mqttConnectedAt >= STATE_RESTORE_TIMEOUT)
    {
      DEBUG_PRINTLN("No retained state found, keeping the output off");
      stateRestored = true;
      mqttClient.unsubscribe(topicState);
      statePublished = false;
    }

    if (!initialPublish)
    {
      DEBUG_PRINT("MQTT discovery publish:");
      if (mqttPublish(topicDiscovery, VERSION, true))
      {
        DEBUG_PRINTLN(" successful");
        initialPublish = true;
      }
      else
      {
        DEBUG_PRINTLN(" FAILED!");
      }
    }

    // Report the state, but not before the old state was restored, so a
    // reboot does not overwrite it with "off"
    if (stateRestored && !statePublished && mqttClient.connected())
    {
      if (mqttPublish(topicState, ledState ? "on" : "off", true))
      {
        statePublished = true;
      }
    }
  }

  // calm down, boy
  delay(10);

  // calling loop at the end as proposed
  mqttClient.loop();
}

// --------------------------------------------------------------------------------
// Standard Libraries - Already Installed if you have ESP32 set up
// --------------------------------------------------------------------------------
#include <ESPmDNS.h>     // For mDNS, helping to find device when IP unknown
#include <FS.h>          // For writing files
#include <SPIFFS.h>      // For writing the config.json to file system
#include <WebServer.h>   // For hosting the settings webpage
#include <WiFi.h>        // For using the WiFi Antenna
#include <WiFiUdp.h>     // For receiving UDP traffic (multicast sACN)

// --------------------------------------------------------------------------------
// Additional Libraries - each one of these will need to be installed.
// --------------------------------------------------------------------------------
#include <ArduinoJson.h>  // https://github.com/bblanchon/ArduinoJson
                          // For compiling config into a json file
#include <sACN.h>         // https://github.com/sstaub/sACN
                          // For decoding the received sACN
#include <WiFiManager.h>  // https://github.com/tzapu/WiFiManager
                          // For auto setup and connection to WiFi networks

// --------------------------------------------------------------------------------
// Default Values for Custom Variables
// --------------------------------------------------------------------------------
bool restartRequired = false;
bool shouldSaveConfig = false;
bool shouldForceConfig = false;

// Define your default values here, if there are different values in config json,
// they are overwritten.
int dmxUniverse = 99;
int dmxStartAddress = 1;
int pwmPin = 16;

// Default custom static IP, 0.0.0.0 = DHCP
String ipAddress = "192.168.0.250";
String ipSubnet = "255.255.255.0";
String ipmDNS = ("wpwm-new");

// --------------------------------------------------------------------------------
// Webserver stuff
// --------------------------------------------------------------------------------
WebServer server(80);

const char* html_form = R"rawliteral(
<!DOCTYPE HTML><html>
<head><title>WPWM Parameters</title>
<meta name="viewport" content="width=device-width, initial-scale=1">
<style>
  input[type="string"] {color: #00dd00; background-color: #333333;}
  input[type="number"] {color: #00dd00; background-color: #333333;}
</style>
</head>
<body bgcolor="#111111">
  <form action="/get">
    <font color="#00dd00">
      <h2><u>WPWM Parameter Editor</u></h2>
      Pressing any <b>Save</b> button saves all settings to the chip.<br>
      <font color="#ff0000">* Indicates a restart will be triggered when changed</font>
      <p><hr><p>
      <font color="#ff0000">*</font>
      IP Address (use 0.0.0.0 for DHCP):<br>
      <input type="string" name="ipAddress" value="%IP_ADDRESS%"><br><br>
      <font color="#ff0000">*</font>
      Subnet:<br>
      <input type="string" name="ipSubnet" value="%IP_SUBNET%"><br><br>
      <font color="#ff0000">*</font>
      mDNS (shortcut to type into web browser):<br>
      <input type="string" name="ipmDNS" value="%IP_MDNS%">.local<br>
      <input type="submit" value="Save">
      <p><hr><p>
      <font color="#ff0000">*</font>
      DMX Universe:<br>
      <input type="number" name="dmxUniverse" value="%DMX_UNIVERSE%"><br><br>
      <font color="#ff0000">*</font>
      DMX Start Address:<br>
      <input type="number" name="dmxStartAddress" value="%DMX_START_ADDRESS%"><br><br>
      <input type="submit" value="Save">
      <p><hr><p>
      <font color="#ff0000">*</font>
      PWM GPIO Pin:<br>
      <input type="number" name="pwmPin" value="%PWM_PIN%"><br><br>
      <font color="#ff0000">*</font>
      <input type="submit" value="Save">
  </form>
</html>
)rawliteral";

// Substitute actual variables into HTML for webserver
void handleRoot() {
  String s = html_form;
  s.replace("%IP_ADDRESS%", ipAddress.c_str());
  s.replace("%IP_SUBNET%", ipSubnet.c_str());
  s.replace("%IP_MDNS%", ipmDNS.c_str());
  s.replace("%DMX_UNIVERSE%", String(dmxUniverse));
  s.replace("%DMX_START_ADDRESS%", String(dmxStartAddress));
  s.replace("%PWM_PIN%", String(pwmPin));

  server.send(200, "text/html", s);
}

// How to handle settings being saved on webserver
void handleGet() {
  Serial.println("Processing GET. Updating the following:");
  if (server.hasArg("ipAddress")) {
    if (ipAddress != server.arg("ipAddress").c_str()) {
      restartRequired = true;
    }
    ipAddress = server.arg("ipAddress").c_str();  // Update the variable
    Serial.print(". IP Address: ");
    Serial.println(ipAddress);
  }
  if (server.hasArg("ipSubnet")) {
    if (ipSubnet != server.arg("ipSubnet").c_str()) {
      restartRequired = true;
    }
    ipSubnet = server.arg("ipSubnet").c_str();  // Update the variable
    Serial.print(". Subnet: ");
    Serial.println(ipSubnet);
  }
  if (server.hasArg("ipmDNS")) {
    if (ipmDNS != server.arg("ipmDNS").c_str()) {
      restartRequired = true;
    }
    ipmDNS = server.arg("ipmDNS").c_str();  // Update the variable
    Serial.print(". mDNS: ");
    Serial.println(ipmDNS);
  }
  if (server.hasArg("dmxUniverse")) {
    if (dmxUniverse != server.arg("dmxUniverse").toInt()){
      restartRequired = true;
    }
    dmxUniverse = server.arg("dmxUniverse").toInt();  // Update the variable
    Serial.print(". DMX Universe: ");
    Serial.println(dmxUniverse);
  }
  if (server.hasArg("dmxStartAddress")) {
    if (dmxStartAddress != server.arg("dmxStartAddress").toInt()){
      restartRequired = true;
    }
    dmxStartAddress = server.arg("dmxStartAddress").toInt();  // Update the variable
    Serial.print(". DMX Start Address: ");
    Serial.println(dmxStartAddress);
  }
  if (server.hasArg("pwmPin")) {
    if (pwmPin != server.arg("pwmPin").toInt()){
      restartRequired = true;
    }
    pwmPin = server.arg("pwmPin").toInt();  // Update the variable
    Serial.print(". PWM Pin: ");
    Serial.println(pwmPin);
  }
  shouldSaveConfig = true;  // save updated values to config.json
  Serial.print("Should save config set to ");
  Serial.println(shouldSaveConfig);
  handleRoot();  //Redirect back to the main page to show updated value
}

// --------------------------------------------------------------------------------
// JSON Variable functions
// --------------------------------------------------------------------------------
// Callback notifying us of the need to save config
void saveConfigCallback() {
  shouldSaveConfig = true;
  Serial.println("Setting shouldSaveConfig to true");
}

void configModeCallback(WiFiManager* myWiFiManager) {
  Serial.println("Entered Config Mode.");
  Serial.print("Config SSID: ");
  Serial.println(myWiFiManager->getConfigPortalSSID());
  Serial.print("Config IP Address: ");
  Serial.println(WiFi.softAPIP());
}

// To Save current values to config file
void saveConfigFile() {
  Serial.println("Attempting to save config file.");
  StaticJsonDocument<512> json;
  json["ipAddress"] = ipAddress;
  json["ipSubnet"] = ipSubnet;
  json["ipmDNS"] = ipmDNS;
  json["dmxUniverse"] = dmxUniverse;
  json["dmxStartAddress"] = dmxStartAddress;
  json["pwmPin"] = pwmPin;

  File configFile = SPIFFS.open("/config.json", "w");
  if (configFile) {
    Serial.println("Opened config.json for writing.");
  }
  if (!configFile) {
    Serial.println("Failed to open config file for writing.");
  }

  serializeJsonPretty(json, Serial);
  if (serializeJson(json, configFile) == 0) {
    Serial.println(F("Failed to write to file"));
  }
  configFile.close();
  Serial.println("I think I saved the data...");
  shouldSaveConfig = false;  // I saved the data, I shouldn't again until told
  if (restartRequired) {
    Serial.println("Restarting ESP.");
    delay(1000);
    ESP.restart();
    delay(5000);
  }
}

// To Load values from config file, replacing in variables
void loadConfigFile() {
  // Read configuration from FS json
  Serial.println("Mounting FS...");

  if (SPIFFS.begin(false)) {
    Serial.println("Mounted file system.");
    Serial.println("Attempting to open config.json.");
    if (SPIFFS.exists("/config.json")) {
      // File exists, read and load
      Serial.println("Reading config file...");
      File configFile = SPIFFS.open("/config.json", "r");
      if (configFile) {
        Serial.println("Opened config file.");
        size_t size = configFile.size();
        // Allocated a buffer to store contents of the file.
        std::unique_ptr<char[]> buf(new char[size]);
        configFile.readBytes(buf.get(), size);
#if defined(ARDUINOJSON_VERSION_MAJOR) && ARDUINOJSON_VERSION_MAJOR >= 6
        DynamicJsonDocument json(1024);
        auto deserializeError = deserializeJson(json, buf.get());
        serializeJson(json, Serial);
        if (!deserializeError) {
#else
        DynamicJsonBuffer jsonBuffer;
        JsonObject& json = jsonBuffer.parseObject(buf.get());
        json.printTo(Serial);
        if (json.success()) {
#endif
          Serial.println("\nParsed json.");

          Serial.println();
          //Serial.println(json);
          Serial.println();

          if (json["ipAddress"].as<String>()) {
            ipAddress = json["ipAddress"].as<String>();
            ipSubnet = json["ipSubnet"].as<String>();
            ipmDNS = json["ipmDNS"].as<String>();
          }
          
          dmxUniverse = json["dmxUniverse"].as<int>();
          dmxStartAddress = json["dmxStartAddress"].as<int>();
          pwmPin = json["pwmPin"].as<int>();

          //return true;
        } else {
          Serial.println("Failed to load json config.");
        }
      }
    } else {
      Serial.println("No config.json found.");
      // Format SPIFFS FS for us to save new config.json
      // This may be dangerous???
      SPIFFS.format();
    }
  } else {
    Serial.println("Failed to mount FS.");
  }
  // End read
  //return false;
}

// --------------------------------------------------------------------------------
// sACN & Servo functions
// --------------------------------------------------------------------------------
// sACN Receiver Declarations and Settings
WiFiUDP sacn;
Receiver recv(sacn);
int pwmMostRecentDMXValue = 0;

// sACN Receiver Callback Methods
void dmxReceived() {
  pwmMostRecentDMXValue = recv.dmx(dmxStartAddress);
  
  Serial.print("New DMX value received: ");
  Serial.print(pwmMostRecentDMXValue);

  updatePWM(); // New DMX, now update the PWM
}

// Function to update the servos, may be called manually or when DMX changes
void updatePWM() {
  
  analogWrite(pwmPin, pwmMostRecentDMXValue);

  Serial.println("Updating PWM...");
  Serial.print("DMX Address 1 (");
  Serial.print(dmxStartAddress);
  Serial.print(") Current Value: ");
  Serial.println(pwmMostRecentDMXValue);
}

void sacnTimeout() {
  Serial.println("sACN Timeout!");
}

// --------------------------------------------------------------------------------
// Main functions
// --------------------------------------------------------------------------------
void setup() {
  // Clean FS, for testing
  //SPIFFS.format();

  // Open Serial Connection
  Serial.begin(115200);
  Serial.println();
  delay(2000);

  // Load Variables from Config File
  Serial.println("Attempting to load config file.");
  loadConfigFile();

  // Set output for pwmPin
  pinMode(pwmPin, OUTPUT);

    // Explicitly set station mode
  WiFi.mode(WIFI_STA);

  // WiFiManager ------------------------------------------------------------------
  // Local intialization. Once its business is done, there is no need to keep it around
  WiFiManager wm;

  // Set WM config save notify callback
  wm.setSaveConfigCallback(saveConfigCallback);

  // Set WM config save notify callback
  wm.setAPCallback(configModeCallback);

  // Set static ip, unless 0.0.0.0
  IPAddress _ip, _gw, _sn;
  //char* char_ipAddress = ipAddress.c_str();
  //char* char_ipSubnet = ipSubnet.c_str();
  _ip.fromString(ipAddress);
  _gw.fromString(ipAddress);
  _sn.fromString(ipSubnet);
  wm.setSTAStaticIPConfig(_ip, _gw, _sn);

  // Set WM Hostname
  wm.setHostname(ipmDNS);

  //reset settings - for testing
  //wm.resetSettings();

  //sets timeout until configuration portal gets turned off
  //useful to make it all retry or go to sleep
  //in seconds
  wm.setTimeout(120);

  //fetches ssid and pass and tries to connect
  //if it does not connect it starts an access point with the specified name
  //here  "AutoConnectAP"
  //and goes into a blocking loop awaiting configuration
  if (shouldForceConfig) {
    if (!wm.startConfigPortal("WPWM-AP", "wpwm1234")) {
      Serial.println("Failed to connect and hit timeout");
      delay(3000);
      //reset and try again, or maybe put it to deep sleep
      ESP.restart();
      delay(5000);
    }
  } else {
    if (!wm.autoConnect("WPWM-AP", "wpwm1234")) {
      Serial.println("Failed to connect and hit timeout");
      delay(3000);
      //reset and try again, or maybe put it to deep sleep
      ESP.restart();
      delay(5000);
    }
  }

  // Check if current IP and Subnet match, update variables ----------------------
  // Should only be needed if changing WiFi networks, to grab new IP entered
  // into WiFi Manager and save it into variable
  if (ipAddress != "0.0.0.0"); {
    if (ipAddress != WiFi.localIP().toString()) {
      ipAddress = WiFi.localIP().toString();
      ipSubnet = WiFi.subnetMask().toString();
    }
  }

  // Start mDNS service ----------------------------------------------------------
  if (MDNS.begin(ipmDNS)) {
    Serial.println("MDNS responder started");
    MDNS.addService("http", "tcp", 80);
  } else {
    Serial.println("Error starting mDNS.");
  }

  // Webserver to Update Parameters ----------------------------------------------
  server.on("/", handleRoot);
  server.on("/get", handleGet);
  server.begin();
  Serial.println("HTTP server started");

  // sACN Callbacks --------------------------------------------------------------
  recv.callbackDMX(dmxReceived);
  recv.callbackTimeout(sacnTimeout);
  recv.begin(dmxUniverse);
  Serial.print("Started listening to sACN on Universe ");
  Serial.println(dmxUniverse);
}

void loop() {
  // Updates ---------------------------------------------------------------------
  recv.update();         // sACN
  server.handleClient(); // WebServer
  //MDNS.update();       // Throwing error, but mDNS seems to be functional?

  // Save the custom parameters to FS --------------------------------------------
  if (shouldSaveConfig) {
    Serial.print("Calling save config function.");
    saveConfigFile();
  }

}

#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <TFT_eSPI.h>
#include <TJpg_Decoder.h>
#include <ArduinoJson.h>
#include <SpotifyEsp32.h>

TFT_eSPI tft = TFT_eSPI();

//wifi and spotify info
const char* WIFI_SSID     = "Gabmatt";
const char* WIFI_PASSWORD = "mekk3n11";

const char* CLIENT_ID     = "1f3722ce550641cea8200a52e26080f1";
const char* CLIENT_SECRET = "6eff1c1880d84acea50032e33d07ffb8";
const char* REFRESH_TOKEN = "AQC3iydmFFXd1EN-b9uYOb7hDdidGwViN32DUcTIoO9TkBQdGvLkImdv4Yh-sHRHIZWJY5IzD7lomRrK5H0kithJBxN8f-5s_gNx1aB5nVF3SpkYlUVox3pQ_aIN0QqbPa8";
// ======================================================

Spotify sp(CLIENT_ID, CLIENT_SECRET, REFRESH_TOKEN);
String lastAlbumUrl = "";
String lastTrackId = "";

int buttonSkip = 19;
int buttonPrev = 32;
int pausePlay = 27;

int volUp = 14;
int volDown = 13;
int volStep = 10;
int currentVolume = 50;

int lastButtonState = 0;
int debounceDelay = 200; 


//decoding jpg to pixels for tft display
bool tft_output(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t* bitmap) {
  if (y >= tft.height()) return false;
  tft.pushImage(x, y, w, h, bitmap);
  return true;
}

bool drawAlbumArt(const String& url) {
  if (url.length() == 0 || url == "null") return false;

  Serial.println("Downloading: " + url);

  //wifi socket for connection
  WiFiClientSecure client;
  client.setInsecure();

  //makes http connection to the url
  HTTPClient http;
  if (!http.begin(client, url)) {
    Serial.println("HTTP begin failed");
    return false;
  }

  //makes http GET request to the url to download the image and checks if the request was successful
  int httpCode = http.GET();
  if (httpCode != HTTP_CODE_OK) {
    Serial.printf("HTTP GET failed, code: %d\n", httpCode);
    http.end();
    return false;
  }

  //checks if the content length is a valid byte size
  int len = http.getSize();
  if (len <= 0) {
    Serial.println("invalid content length");
    http.end();
    return false;
  }

  //allocates memory for the jpg image
  uint8_t* jpgBuffer = (uint8_t*)malloc(len);
  if (!jpgBuffer) {
    Serial.println("Out of ram");
    http.end();
    return false;
  }

  //reads and checks all bytes from the Wi-Fi stream in chunks
  WiFiClient* stream = http.getStreamPtr();
  int bytesRead = 0;
  unsigned long timeout = millis();
  
  //reads bytes while connection is still active
  //downloads the image in chunks butif it times out for >5s then it stops to prevent an infinite loop
  while (http.connected() && bytesRead < len && (millis() - timeout < 5000)) {
    size_t available = stream->available();
    if (available) {
      int readNow = stream->readBytes(jpgBuffer + bytesRead, min((size_t)(len - bytesRead), available));
      bytesRead += readNow;
      timeout = millis();
    }
    delay(1);
  }
  http.end();

  //checks whether the read bytes are equal to the previous recorded content length
  if (bytesRead != len) {
    Serial.printf("Incomplete download: %d / %d bytes\n", bytesRead, len);
    free(jpgBuffer);
    return false;
  }

  //position of album image
  JRESULT res = TJpgDec.drawJpg(45, 40, jpgBuffer, len);
  Serial.printf("TJpgDec result: %d (0 = OK)\n", res);

  free(jpgBuffer);
  return (res == JDR_OK);
}

void drawTrackInfo(const String& title, const String& artist) {
  tft.setTextDatum(TC_DATUM);          // center-top alignment
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextWrap(false);

  tft.fillRect(0, 210, 240, 60, TFT_BLACK);   // clear the text area

  //splits the song title in half if its too long for screen width
  if(tft.textWidth(title, 2) > 240){
    int midTitle = title.length() / 2;
    int splitTitle = title.indexOf(' ', midTitle);
    
    if(splitTitle == -1){
      splitTitle = title.lastIndexOf(' ', midTitle);
    }
    
    if(splitTitle != -1){
      String half1 = title.substring(0, splitTitle);
      String half2 = title.substring(splitTitle + 1);

      tft.drawString(half1, 120, 210, 2);
      tft.drawString(half2, 120, 228, 2);
      
      tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
      tft.drawString(artist, 120, 248, 2);
    }
  }
  else{
    tft.drawString(title, 120, 210, 2);     

    tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    tft.drawString(artist, 120, 235, 2);
  } 

}

//pause/play function
void PausePlay(){
  tft.fillRect(108, 266, 24, 20, TFT_BLACK);
  if(sp.is_playing()){
    response res = sp.pause_playback();
    Serial.printf("Pause Status: %d\n", res.status_code);
    Serial.println("Spotify Paused");
  }
  else {
    response res = sp.start_a_users_playback();

    Serial.printf("Play Status: %d\n", res.status_code);
    Serial.println("Spotify Playing");
  }
}

void Icon(){

  if(sp.is_playing()){
    tft.fillRect(110, 266, 5, 18, TFT_WHITE);
    tft.fillRect(120, 266, 5, 18, TFT_WHITE);
  }
  else {
    tft.fillTriangle(110, 266, 110, 284, 125, 275, TFT_WHITE);
  }
}



//function for changing volume and displaying its status on the tft
void applyVolume(int vol) {
  currentVolume = constrain(vol, 0, 100);

  //displays volume percent at the bottom of the screen
  tft.fillRect(0, 290, 280, 25, TFT_BLACK);
  tft.setTextDatum(TC_DATUM);
  tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
  tft.setTextWrap(false);
  tft.drawString(String(currentVolume) + "%", 120, 300, 1);

  response res = sp.set_volume(currentVolume);
}


void setup() {

  Serial.begin(115200);
  tft.init();
  tft.setRotation(2);
  tft.fillScreen(TFT_BLACK);
  tft.setSwapBytes(true);
  TJpgDec.setJpgScale(2);
  TJpgDec.setCallback(tft_output);


  //connects to wifi and will run until connection successful before moving to next code
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  WiFi.setSleep(false);

  tft.print("Connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    tft.print(".");
    delay(500);
  }
  tft.println("\nWiFi Connected!");

  //connects to spotify and runs until successful before moving to next code
  sp.begin();
  while (!sp.is_auth()) {
    sp.handle_client();
  }
  tft.println("Spotify Authenticated!");

  delay(2000);

  tft.fillScreen(TFT_BLACK);

  pinMode(buttonSkip, INPUT_PULLUP);
  pinMode(buttonPrev, INPUT_PULLUP);
  pinMode(pausePlay, INPUT_PULLUP);
  pinMode(volUp, INPUT_PULLUP);
  pinMode(volDown, INPUT_PULLUP);

}

void loop() {
  JsonDocument filter;
  //filter grabs all URLs in the images array
  filter["item"]["album"]["images"][0]["url"] = true;
  filter["item"]["name"] = true;
  filter["item"]["artists"][0]["name"] = true;
  
  response res = sp.get_currently_playing_track(filter);
  Serial.printf("Spotify Status: %d\n", res.status_code);

  if (res.status_code == 200) {
    
    //extracts album image, song name, and artist name from json
    String albumUrl = res.reply["item"]["album"]["images"][1]["url"].as<String>();
    String songName   = res.reply["item"]["name"].as<String>(); //Pulls the song name from array
    String artistName = res.reply["item"]["artists"][0]["name"].as<String>(); //Pulls artist name
    
    Serial.println("Album URL: " + albumUrl);
    Serial.println("Song: " + songName);
    Serial.println("Artist: " + artistName);

    //calls functions for image and track info to display on tft 
    if ((albumUrl != lastAlbumUrl && albumUrl != "null") || songName != lastTrackId) {
      if (drawAlbumArt(albumUrl)) {
        lastAlbumUrl = albumUrl;
      }
      drawTrackInfo(songName, artistName);
      lastTrackId = songName;
    }

    applyVolume(currentVolume);
    Icon();

  }

  //calls pauseplay function and skip/prev 
  unsigned long startWait = millis();
  while (millis() - startWait < 3000) {
    if (digitalRead(buttonSkip) == LOW) {
      sp.skip_to_next();
      tft.fillRect(108, 266, 24, 20, TFT_BLACK);
      break; // Exit wait early so screen updates right away
    }
    if (digitalRead(buttonPrev) == LOW) {
      sp.skip_to_previous();
      tft.fillRect(108, 266, 24, 20, TFT_BLACK);
      break;
    }
    delay(10);

    if(digitalRead(pausePlay) == LOW){
      PausePlay();
      break;
    }
    if(digitalRead(volUp) == LOW){
      delay(100);
      applyVolume(currentVolume + volStep);
    }
    if(digitalRead(volDown) == LOW){
      delay(100); 
      applyVolume(currentVolume - volStep);
    }
  }


}



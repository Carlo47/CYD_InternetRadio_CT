/**
 * Program      CYD_InternetRadio_CT.cpp
 * Author       2024-12-08 Charles Geiser (https://www.dodeka.ch)
 *              2025-05-05 Updated to work again with the modified 
 *                         AudioTools and ESP32AsyncWebserver libraries
 *              2025-07-25 Bug in panelText() eliminated
 *              2025-09-02 Platformio and source code adapted to use Arduino Framework 3.3.0 
 *                         To do this, you need to install the Platformio extension 
 *                         pioarduino IDE and replace in platformio.ini the line 
 *                         platform = espressif32 
 *                         with 
 *                         platform = https://github.com/pioarduino/platform-espressif32/releases/download/55.03.30-2/platform-espressif32.zip.
 *  
 * Purpose      The program shows how to use some functions of the versatile 
 *              AudioTools library by Phil Schatzmann and how to realize an 
 *              internet radio with touch screen operation.
 * 
 *              The initial WiFi connection is established with the cell phone 
 *              using AutoConnectAP and calling up the website 192.168.4.1  
 * 
 * Board        ESP32-8048S043C, a variant of the CYD or Cheap Yellow Display
 *              with a capacitive 4.3" touch screen of size 800x480 pixels
 * 
 *              We need 3 GPIO pins for the external i2s decoders. However, only the 
 *              following are available on the external ports:
 *                Port P1
 *                  GND
 *                  RXD
 *                  TXD
 *                  5V
 * 
 *                Port P2     used for
 *                  GPIO 19   i2c sda
 *                  GPIO 11   spi mosi SD card
 *                  GPIO 12   spi sclk SD card
 *                  GPIO 13   spi miso SD card
 * 
 *                Port P3     used for
 *                  GPIO 17   free
 *                  GPIO 18   free
 *                  GPIO 19   i2c sda
 *                  GPIO 20   i2c scl
 *              
 *              Using the 3 SPI pins from port P2 for the I2S audio, we can 
 *              no longer control the SD card. If we use the 2 free GPIOs from 
 *              port P3, we are still missing one pin. This means we cannot 
 *              operate I2S audio and the SD card at the same time.
 * 
 * Remarks      To display metadata with correct german "Umlaute" we must
 *              supply a font with a coding range from 32 to 255. For this 
 *              purpose, we can convert the ttf font Calibri or any other  
 *              with the fontconvert tool and include the resulting .h file.
 * 
 *              fontconvert c:\windows\fonts\calibri.ttf 12 32 255 > Calibri12pt8b.h  
 * 
 *           👉 The new AudioTools library needs arduino framework 3.x which is not
 *              supported in platformio so we have to add this line in platformio.ini:
 *                platform = https://github.com/pioarduino/platform-espressif32/releases/download/stable/platform-espressif32.zip
 *              instead of
 *                platform = espressif32
 * 
 *           👉 We must patch the file Bus_RGB.cpp of the LovyanGFX library
 *              ..\.pio\libdeps\esp32-8048S043C\LovyanGFX\src\lgfx\v1\platforms\esp32s3\Bus_RGB.cpp line 98
 *              Comment this line          
 *                //gpio_hal_iomux_func_sel(GPIO_PIN_MUX_REG[pin], PIN_FUNC_GPIO);
 *              and insert this line
 *                gpio_iomux_out(pin, PIN_FUNC_GPIO, false);
 * 
 *              
 * Wiring   With 2 external MAX98357A PCM Class D Amplifier
 *                             .-----------------. 
 *                  11 -->     o LRC             |  
 *                  17 -->     o BCLK       MAX  |
 *                  18 -->     o DIN       98357 |
 *                             o Gain            |   Spkr right
 *         5V Vin ---[560K]----o SD              |    _/|
 *                 GND -->     o GND             o---|  |
 *                 5V  -->     o Vin (5V)        o---|_ |
 *                             `-----------------´     \|   
 *                             .-----------------. 
 *                  11 -->     o LRC             |  
 *                  17 -->     o BCLK       MAX  |
 *                  18 -->     o DIN       98357 |
 *                             o Gain            |   Spkr left
 *         5V Vin ---[180K]----o SD              |    _/|
 *                 GND -->     o GND             o---|  |
 *                 5V  -->     o Vin (5V)        o---|_ |
 *                             `-----------------´     \|
 *
 * References   https://github.com/pschatzmann
 *              https://github.com/pschatzmann/arduino-audio-tools
 *              https://github.com/pschatzmann/arduino-audio-tools/wiki/Volume-Control
 *              https://www.analog.com/media/en/technical-documentation/data-sheets/MAX98357A-MAX98357B.pdf
 * 
 *              How to convert ttf fonts see:
 *              https://www.youtube.com/watch?v=L8MmTISmwZ8
 *              https://github.com/KrisKasprzak/FontConvert/blob/main/FontConvert.zip
 *              http://oleddisplay.squix.ch/
 * 
 *              A true RGB565 colour picker:
 *              https://chrishewett.com/blog/true-rgb565-colour-picker/
 */
// Next 2 lines only for arduino framework < 3.x
//#define WEBSERVER_H         // Workaround to eliminate conflicting definitions
//#define HTTP_ANY 0b01111111 // in the libs AudioTools and ESP32AsyncWebserver

#include <SD.h>
#include <AudioTools.h>
#include <AudioTools/AudioCodecs/CodecMP3Helix.h>
#include "ESP32AutoConnect.h"
#include "UiComponents.h"
#include "Calibri8pt8b.h"
#include "Calibri12pt8b.h"
#include "Calibri18pt8b.h"
#include "Wait.h"

const char NTP_SERVER_POOL[] = "ch.pool.ntp.org";
const char TIME_ZONE[]       = "MEZ-1MESZ-2,M3.5.0/02:00:00,M10.5.0/03:00:00";
const char HOST_NAME[]       = "CYD-RADIO";

const int I2S_WSEL = GPIO_NUM_11;  // --> WSEL |              --> LRC  |
const int I2S_BCLK = GPIO_NUM_17;  // --> BCKL |UDA1334A      --> BCLK |MAX98357
const int I2S_DOUT = GPIO_NUM_18;  // --> DIN  |              --> DIN  |

AsyncWebServer server(80);

I2SConfig config;
ICYStream url(DEFAULT_BUFFER_SIZE);  // or use URLStream url(1024), but no meta data available
I2SStream i2s;                       // final output of decoded stream, fetched to the external DAC
VolumeStream volume(i2s);
EncodedAudioStream outDecoded(&volume, new MP3DecoderHelix()); // decode stream and route it to the volume control

StreamCopy copier(outDecoded, url);  // copies mp3-stream from url to the decoder

Task task("copier", 12*1024, 1, 1);

using Action = void(&)(LGFX &lcd);
using Radiostation = struct rs{ const char *name; const char *url; };

//                    Text       Background  Border      Shadow      Font
UiTheme dateTimeTheme(TFT_GREEN, DARKERGREY, DARKERGREY, DARKERGREY, &fonts::FreeSans12pt7b);

enum class ROTATION { LANDSCAPE_USB_RIGHT, PORTRAIT_USB_UP, 
                      LANDSCAPE_USB_LEFT,  PORTRAIT_USB_DOWN };

LGFX lcd;
GFXfont myFont = fonts::DejaVu18;
Wait waitDateTime(1000);  // diplay date and time every second
Preferences prefs;        // stores current station and volume
SPIClass sdcardSPI(HSPI);

extern void nop(LGFX &lcd);
extern void initESP32AutoConnect(AsyncWebServer &webServer, Preferences &prefs, const char hostname[]);
extern void initDisplay(LGFX &lcd, uint8_t rot, GFXfont *theFont=&myFont, Action greet=nop);
//extern bool initWiFi(const char ssid[], const char password[], const char hostname[]);
extern void initPrefs();
extern void printPrefs();
extern void printSystemInfo();
extern void initSDCard(SPIClass &spi);
extern void printSDCardInfo();
extern void listFiles(File dir, int indent=0);
extern bool saveBmpToSD_16bit(LGFX &lcd, const char *filename);
extern bool saveBmpToSD_24bit(LGFX &lcd, const char *filename);
extern GFXfont defaultFont;

Radiostation radioStation[] =
{
  { "MDR-Klassik", "http://mdr-284350-0.cast.mdr.de/mdr/284350/0/mp3/high/stream.mp3" },
  { "SRF1 AG-SO",  "http://stream.srg-ssr.ch/m/regi_ag_so/mp3_128" },
  { "SRF2",        "http://stream.srg-ssr.ch/m/drs2/mp3_128" },
  { "SRF3",        "http://stream.srg-ssr.ch/m/drs3/mp3_128" },
  { "SRF4 NEWS",   "http://stream.srg-ssr.ch/m/drs4news/mp3_128" },
  { "SWISS CLASSIC",     "http://stream.srg-ssr.ch/m/rsc_de/mp3_128" },
  { "SWISS JAZZ",        "http://stream.srg-ssr.ch/m/rsj/mp3_128" },
  { "Svizra Rumantscha", "http://stream.srg-ssr.ch/m/rr/mp3_128" },
  { "SRF Virus",         "http://streaming.swisstxt.ch/m/drsvirus/mp3_128" },
  { "MUSIKWELLE",        "http://stream.srg-ssr.ch/m/drsmw/mp3_128" },
  { "BLASMUSIK",       "http://stream.bayerwaldradio.com/allesblasmusik" },
  { "Klassik Radio",   "http://live.streams.klassikradio.de/klassikradio-deutschland/stream/mp3" },
  { "Radio Classique", "http://radioclassique.ice.infomaniak.ch/radioclassique-high.mp3" },
  { "France Musique",  "http://icecast.radiofrance.fr/francemusique-midfi.mp3" },
  { "France Musique Plus", "http://icecast.radiofrance.fr/francemusiqueclassiqueplus-midfi.mp3" },
  { "BR Klassik",      "https://dispatcher.rndfnk.com/br/brklassik/live/mp3/mid" },
  { "DLF",        "http://st01.dlf.de/dlf/01/128/mp3/stream.mp3" },
  { "WDR",        "https://wdr-wdr2-rheinland.icecastssl.wdr.de/wdr/wdr2/rheinland/mp3/128/stream.mp3" },
  { "WDR 1 Live", "http://www.wdr.de/wdrlive/media/einslive.m3u" },
  { "SWR1 BW"     "https://liveradio.swr.de/sw282p3/swr1bw/" },
  { "SWR2",       "https://liveradio.swr.de/sw282p3/swr2/" },
  { "SWR3",              "https://liveradio.swr.de/sw282p3/swr3/" },
  { "SWR4 BW",           "https://liveradio.swr.de/sw282p3/swr4bw/" },
  { "Blues Mobile",      "https://strm112.1.fm/blues_mobile_mp3" },
  { "Jazz MMX",          "http://jazz.streamr.ru/jazz-64.mp3" },
  { "HIT Radio FFH MP3", "http://mp3.ffh.de/radioffh/hqlivestream.mp3" },
  { "Capital London", "http://vis.media-ice.musicradio.com/CapitalMP3" },
  { "ORF",            "https://orf-live.ors-shoutcast.at/vbg-q1a" },
  { "Beatles Radio",  "http://www.beatlesradio.com:8000/stream/1/" },
};
constexpr int nbrRadiostations = sizeof(radioStation) / sizeof(radioStation[0]);
int   currentStation = 5;    // preselected station
float currentVolume  = 0.33; // initial loudness

// Forward declaration of functions
void firstStation();
void lastStation();
void nextStation();
void prevStation();
void showCurrent();
void initAudio();
void cbShowMetaData(MetaDataType info, const char *str, int len);


class UiPanelTitle : public UiPanel
{
    public:
        UiPanelTitle(LGFX &lcd, int x, int y, int w, int h, int bgColor, bool hidden=true) : 
            UiPanel(lcd, x, y, w, h, bgColor, hidden)
        {
            if (! _hidden) { show(); }
        }

        void show()
        {
            UiPanel::show();
            _lcd.setTextDatum(textdatum_t::middle_center);
            panelText(400, 50, "CYD Web Radio", TFT_MAROON, fonts::DejaVu56);
        }
    private:
};


class UiPanelDateTime : public UiPanel
{
    public:
      UiPanelDateTime(LGFX &lcd, int x, int y, int w, int h, int bgColor, bool hidden=true) :
        UiPanel(lcd, x, y, w, h, bgColor, hidden)
      {
        if (! _hidden) { show(); }
      }

      void updateDateTime();

      void show()
      {
          UiPanel::show();
          for (int i = 0; i < _btns.size(); i++)
          {
              _btns.at(i)->draw();
          }
      }

    private:
        UiButton *_theTime = new UiButton(this, _x+8,  _y+2,  94, 24, dateTimeTheme, "");
        UiButton *_theDate = new UiButton(this, _x+670, _y+2, 122, 24, dateTimeTheme, "");
        
        std::vector<UiButton *> _btns = { _theTime, _theDate }; 
};


class UiPanelMetaData : public UiPanel
{
    public:
        UiPanelMetaData(LGFX &lcd, int x, int y, int w, int h, int bgColor, bool hidden=true) : 
            UiPanel(lcd, x, y, w, h, bgColor, hidden) 
        {
          if (! _hidden) 
          {  
            show(); 
            panelText(5, 18, "Composer", TFT_WHITE, Calibri18pt8b);
            panelText(5, 48, "Opus", TFT_WHITE, Calibri12pt8b); 
          }
        } 
        
        void show()
        {
        UiPanel::show();
        }
};


class UiPanelRadio : public UiPanel
{
    public:
        UiPanelRadio(LGFX &lcd, int x, int y, int w, int h, int bgColor, bool hidden=true) : 
            UiPanel(lcd, x, y, w, h, bgColor, hidden)
        {
            if (! _hidden) { show(); }
        }

        void show()
        {
            UiPanel::show();
            for (int i = 0; i < _btns.size(); i++)
            {
                _btns.at(i)->draw();
            }
        }

        void handleKeys(int x, int y);
        std::vector<UiButton *> getButtons() { return _btns; }

    private:
      int D = 10; // distance from the left panel side
      int d = 8;  // distance between buttons
      int wBtn = 110;
      int hBtn = 65;
      UiButton  *_station  = new UiButton(this,  _x+D,              _y+20,    50, 40, defaultTheme, "", ""); 
      UiHslider *_volume   = new UiHslider(this, _x+195,            _y+80,   480, 32, 0x24be, "Volume");
      UiLed     *_mute     = new UiLed(this,     _x+35,             _y+95,    20, 0x24be, "mute");
      UiButton  *_recall   = new UiButton(this,  _x+D,              _y+140, wBtn, hBtn, "recall"); 
      UiButton  *_store     = new UiButton(this,  _x+D,             _y+215, wBtn, hBtn, "store");
      UiButton  *_first    = new UiButton(this,  _x+195,            _y+215, wBtn, hBtn, "<<", "");
      UiButton  *_next     = new UiButton(this,  _x+195+wBtn+d,     _y+215, wBtn, hBtn, "<", "");
      UiButton  *_previous = new UiButton(this,  _x+195+2*wBtn+4*d, _y+215, wBtn, hBtn, ">", "");
      UiButton  *_last     = new UiButton(this,  _x+195+3*wBtn+5*d, _y+215, wBtn, hBtn, ">>", "Stations");
      UiLed     *_screenShot = new UiLed(this,   _x+640,            _y+165,   20, 0x0540, "ScrnShot", true);
      
      std::vector<UiButton *> _btns = { _station, _volume, _first, _next, _previous, _last, _store, _recall, _mute, _screenShot};
};

// Declare pointers to the panels and initialize them with nullptr
UiPanelTitle    *panelTitle = nullptr;
UiPanelDateTime *panelDateTime = nullptr;
UiPanelMetaData *panelMetaData = nullptr;
UiPanelRadio    *panelRadio = nullptr; 

// Declare the static class variable again here in main
std::vector<UiPanel *> UiPanel::panels;


void startPlaying(int station, float loudness)
{
  volume.setVolume(loudness);
  UiHslider* s = reinterpret_cast<UiHslider *>(panelRadio->getButtons().at(1));
  s->slideToValue(loudness);
  url.end();
  url.begin(radioStation[station].url, "audio/mp3");
  url.setMetadataCallback(cbShowMetaData);
  outDecoded.begin();
  task.begin([](){copier.copy();});
  log_i("--> done");
}


void stopPlaying()
{
  task.end();
  //panelMetaData->show();
  vTaskDelay(100/portTICK_PERIOD_MS);
  log_i("--> done");
}


void firstStation()
{
  currentStation = 0;
  stopPlaying();
  startPlaying(currentStation, currentVolume); 
  showCurrent();
}


void lastStation()
{
  currentStation = nbrRadiostations - 1;
  stopPlaying();
  startPlaying(currentStation, currentVolume);
  showCurrent();
}


void nextStation()
{
  currentStation++;
  if (currentStation == nbrRadiostations) currentStation = 0;
  stopPlaying();
  startPlaying(currentStation, currentVolume);
  showCurrent();
}


void prevStation()
{
  if (currentStation == 0) currentStation = nbrRadiostations;
  currentStation--;
  stopPlaying();
  startPlaying(currentStation, currentVolume);
  showCurrent();
}

void storePreferences()
{
  prefs.begin("SETTINGS");
  prefs.putInt("STATION", currentStation);
  prefs.putFloat("VOLUME", currentVolume);
  prefs.end();
  log_i("Settings stored to Preferences");
}

void recallPreferences()
{
  prefs.begin("SETTINGS");
  currentStation = prefs.getInt("STATION");
  currentVolume = prefs.getFloat("VOLUME");
  prefs.end();
  log_i("station=%d, volume=%f", currentStation, currentVolume);
  stopPlaying();
  startPlaying(currentStation, currentVolume);
  showCurrent();
  log_i("Settings recalled from Preferences");
}

void showCurrent() 
{
  panelRadio->getButtons().at(0)->updateValue(currentStation);
  panelRadio->getButtons().at(0)->clearLabel();
  panelRadio->getButtons().at(0)->setLabel(radioStation[currentStation].name);
  panelMetaData->show();  // Clear metadata of previous station
  panelMetaData->panelText(5, 18, "Composer", TFT_WHITE, Calibri18pt8b);
  panelMetaData->panelText(5, 48, "Opus", TFT_WHITE, Calibri12pt8b);
  Serial.printf_P(PSTR("Current Station: %s --> %s\n"), radioStation[currentStation].name, radioStation[currentStation].url);
};


void cbShowMetaData(MetaDataType info, const char *str, int len)
{
  String txt;
  int indexDash;

  switch (info)
  {
    case MetaDataType::Title:
      log_i("%s", MetaDataTypeStr[MetaDataType::Title]);
      log_i("%s", str);
      indexDash = String(str).indexOf(" -"); //log_i("index dash = %d", indexDash);
      panelMetaData->show();
      txt = String(str).substring(0, indexDash);
      panelMetaData->panelText(5, 18, txt, TFT_WHITE, Calibri18pt8b);
      txt = String(str).substring(indexDash > 0 ? indexDash+3 : 0);
      panelMetaData->panelText(5, 48, txt, TFT_WHITE, Calibri12pt8b);
    break;
    case MetaDataType::Artist:
      log_i("%s", MetaDataTypeStr[MetaDataType::Artist]);
    break;
    case MetaDataType::Album:
      log_i("%s", MetaDataTypeStr[MetaDataType::Album]);
      log_i("%s", str);
    break;
    case MetaDataType::Genre:
      log_i("%s", MetaDataTypeStr[MetaDataType::Genre]);
      log_i("%s", str);
    break;
    case MetaDataType::Name:
      log_i("%s", MetaDataTypeStr[MetaDataType::Name]);
      log_i("%s", str);
    break;
    case MetaDataType::Description:
      log_i("%s", MetaDataTypeStr[MetaDataType::Description]);
      log_i("%s", str);
    break;
  }
}


void toggleMuted(UiLed * m)
  {
    m->toggle();
    if (m->isOn())
    {
      volume.setVolume(0.0);
      m->clearLabel();
      m->setLabel("muted");
      log_i("Volume set to 0.0");
    }
    else
    {
      volume.setVolume(currentVolume);
      m->clearLabel();
      m->setLabel("mute");
      log_i("Volume set to %3.1f", currentVolume);
    } 
    vTaskDelay(500/portTICK_PERIOD_MS); 
  }

  /**
   * Save a screenshot to SD card 
   */
  void takeScreenShot()
  {
    tm   rtcTime;
    char buf[48];
    int  bufSize = sizeof(buf);
    getLocalTime(&rtcTime);
    strftime(buf, bufSize, "/Screenshots/Scr%Y%m%d_%H%M%S.bmp", &rtcTime); 
    i2s.end();           // stop i2s to free GPIO also used for SD card
    stopPlaying();
    initSDCard(sdcardSPI);
    saveBmpToSD_24bit(lcd, buf) ? log_i("screenshot %s saved to SD card", buf) : log_i("saving screensho failed");
    SD.end();
    sdcardSPI.end();
    i2s.begin(config);  //stop SPI to free GPIO also used for i2s audio
    startPlaying(currentStation, currentVolume);
  }


void UiPanelRadio::handleKeys(int x, int y)
{
  UiHslider *slider;
  double loudness;

    for (int i = 0; i < _btns.size(); i++)
    {
        if (_btns.at(i)->touched(x, y)) 
        {
            log_i("Key pressed: %d", i);
            switch(i)
            {
                case 0: // station
                break;

                case 1: // slider
                  slider = (UiHslider *)_btns.at(i);
                  slider->slideToPosition(x);
                  slider->getValue(loudness);
                  currentVolume = (float)loudness;
                  volume.setVolume(currentVolume);                      
                break;

                case 2:  
                  firstStation();   
                break;

                case 3:
                  prevStation();                   
                break;

                case 4: // first
                  nextStation();                   
                break;

                case 5: // previous
                  lastStation();
                break;

                case 6: // store
                  storePreferences();
                break;

                case 7: // recall
                  recallPreferences();
                break;

                case 8: // mute
                  toggleMuted((UiLed *)_btns.at(i));
                break;

                case 9: // takeScreenShot
                  takeScreenShot();
                break;
            }
            delay(100);
        }
    }
}


void UiPanelDateTime::updateDateTime()
{
    tm   rtcTime;
    char buf[12];
    getLocalTime(&rtcTime);
    strftime(buf, sizeof(buf), "%T", &rtcTime); // hh:mm:ss
    _theTime->updateValue(buf);
    strftime(buf, sizeof(buf), "%F", &rtcTime); // YYYY-MM-DD
    _theDate->updateValue(buf);
}


/**
 * Initialize audio output and start playing
 */
void initAudio()
{
  AudioLogger::instance().begin(Serial, AudioLogger::Error);
  // configure i2s stream
  config = i2s.defaultConfig();
  //config.sample_rate = 44100;  default
  //config.bits_per_sample = 16; default
  config.pin_bck  = I2S_BCLK;
  config.pin_ws   = I2S_WSEL;
  config.pin_data = I2S_DOUT;

  i2s.begin(config);
  volume.begin(config);
  log_i("==> done");  
}


/**
 * Initialize the RTC of the ESP32 with the 
 * time zone and a suitable ntp server pool
 */
void initRTC()
{
  configTzTime(TIME_ZONE, NTP_SERVER_POOL);
  log_i("===> done");
}


void initPanels()
{
  // Create the panels and show them (argument hidden is set to false)
  panelTitle    = new UiPanelTitle(lcd, 0, 0,  lcd.width(), 85, 0x22f8,  false);
  panelDateTime = new UiPanelDateTime(lcd, 0, 85, lcd.width(), 30, DARKERGREY, false);
  panelMetaData = new UiPanelMetaData(lcd, 0, 115, lcd.width(), 70, 0x1a72, false);
  panelRadio    = new UiPanelRadio(lcd, 0, 185, lcd.width(), lcd.height()-185, 0x21ab,  false);

  // Initialize the static class variable with all panels
  UiPanel::panels = { panelTitle, panelDateTime, panelMetaData, panelRadio };

  panelRadio->getButtons().at(0)->updateValue(currentStation);
  panelRadio->getButtons().at(0)->setLabel(radioStation[currentStation].name);
  UiHslider *s = reinterpret_cast<UiHslider *>(panelRadio->getButtons().at(1));
  s->setRange(0.0, 1.0);
  s->slideToValue(currentVolume);
}


void setup()
{
  Serial.begin(115200);
  printSystemInfo();
  initDisplay(lcd, static_cast<uint8_t>(ROTATION::LANDSCAPE_USB_RIGHT));
  initESP32AutoConnect(server, prefs, HOST_NAME);
  initRTC();
  initPrefs();
  printPrefs();
  initPanels();
  initSDCard(sdcardSPI);
  printSDCardInfo();       
  listFiles(SD.open("/"));
  SD.end();        
  sdcardSPI.end(); //stop SPI to free GPIO also used for i2s audio
  initAudio();
  startPlaying(currentStation, currentVolume);
  waitDateTime.begin();
  log_i("==> done");
}


void loop()
{
  int x, y;
  
  if (!panelDateTime->isHidden() && waitDateTime.isOver()) { panelDateTime->updateDateTime(); }
  if (lcd.getTouch(&x, &y))
  {
      Serial.printf("Key pressed at %3d, %3d\n", x, y);
      if (!panelRadio->isHidden()) panelRadio->handleKeys(x, y);
      vTaskDelay(200/portTICK_PERIOD_MS);
  }
}
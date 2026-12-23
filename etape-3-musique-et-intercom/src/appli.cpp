// Liaison avec l'appli Android « Mes modules ESP32 » : voir include/appli.h
#include <Arduino.h>
#include "appli.h"

#if REGLAGES_PAR_APPLI
#include <BLEDevice.h>
#include <BLEServer.h>
#include <Preferences.h>
#include "BluetoothA2DPSink.h"
#include "config.h"

// Variables et fonctions du programme principal (main.cpp)
extern BluetoothA2DPSink a2dp;
extern volatile int volume;
extern volatile bool microCoupe, enEmission;
extern volatile int32_t niveauMicro, seuilVox, gainMicro, musiquePendantVoix;
extern volatile uint32_t dernierPaquetMs, paquetsRecus, paquetsPerdus, paquetsEnvoyes;
extern uint8_t groupeIntercom, canalWifi;
void appliquerVolume(int nouveau);
void garderUnReglage(const char* cle, int valeur);

namespace {

#define UUID_SERVICE "1c0e0001-6b7a-4c1e-9f3d-2a5b8c7d9e01"
#define UUID_ETAT    "1c0e0002-6b7a-4c1e-9f3d-2a5b8c7d9e01"
#define UUID_ORDRE   "1c0e0003-6b7a-4c1e-9f3d-2a5b8c7d9e01"
#define UUID_REPONSE "1c0e0004-6b7a-4c1e-9f3d-2a5b8c7d9e01"

BLECharacteristic* etat = nullptr;
BLECharacteristic* reponse = nullptr;
QueueHandle_t ordres = nullptr;
struct Ordre { char texte[40]; };
volatile bool telephoneConnecte = false;

String decrireLEtat() {
  char json[400];
  snprintf(json, sizeof(json),
           "{\"m\":\"intercom\",\"n\":\"%s\",\"fw\":\"%s\",\"vol\":%d,\"mic\":%d,\"niv\":%ld,\"em\":%d,\"voix\":%d,"
           "\"tel\":%d,\"lec\":%d,\"env\":%lu,\"rec\":%lu,\"per\":%lu,\"seuil\":%ld,\"gain\":%ld,\"baisse\":%ld,"
           "\"grp\":%u,\"canal\":%u,\"ram\":%u}",
           NOM_BLUETOOTH, VERSION_INTERCOM, volume, microCoupe ? 0 : 1, (long)niveauMicro, enEmission ? 1 : 0,
           millis() - dernierPaquetMs < 400 ? 1 : 0, a2dp.is_connected() ? 1 : 0,
           a2dp.get_audio_state() == ESP_A2D_AUDIO_STATE_STARTED ? 1 : 0, (unsigned long)paquetsEnvoyes,
           (unsigned long)paquetsRecus, (unsigned long)paquetsPerdus, (long)seuilVox, (long)gainMicro,
           (long)musiquePendantVoix, groupeIntercom, canalWifi, (unsigned)ESP.getFreeHeap());
  return String(json);
}

// L'état est recalculé à chaque lecture par l'appli (jamais poussé) : aucune file ne peut déborder.
class RappelsEtat : public BLECharacteristicCallbacks {
  void onRead(BLECharacteristic* c) override { c->setValue(decrireLEtat().c_str()); }
};

class RappelsOrdre : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* c) override {
    Ordre o = {};
    auto v = c->getValue();   // std::string (Arduino 2) ou String (Arduino 3)
    strncpy(o.texte, v.c_str(), sizeof(o.texte) - 1);
    xQueueSend(ordres, &o, 0);   // exécuté dans loop(), hors de la pile Bluetooth
  }
};

class RappelsServeur : public BLEServerCallbacks {
  void onConnect(BLEServer*) override { telephoneConnecte = true; Serial.println("Appli connectée (BLE)"); }
  void onDisconnect(BLEServer*) override {
    telephoneConnecte = false;
    Serial.println("Appli déconnectée (BLE)");
    BLEDevice::startAdvertising();   // reste visible pour la prochaine connexion
  }
};

void repondre(const String& texte) {
  Serial.printf("[APPLI] %s\n", texte.c_str());
  if (reponse) reponse->setValue(texte.c_str());
}

bool lireNombre(const String& arg, long mini, long maxi, long& valeur) {
  if (arg.length() == 0) return false;
  for (size_t i = 0; i < arg.length(); i++) if (!isdigit((unsigned char)arg[i])) return false;
  valeur = arg.toInt();
  return valeur >= mini && valeur <= maxi;
}

void executer(String texte) {
  texte.trim();
  const int espace = texte.indexOf(' ');
  String nom = espace < 0 ? texte : texte.substring(0, espace);
  String arg = espace < 0 ? String() : texte.substring(espace + 1);
  nom.toUpperCase();
  arg.trim();
  long n = 0;

  if (nom == "VOLUME" && lireNombre(arg, 0, 100, n)) {
    appliquerVolume(n); garderUnReglage("volume", n);
  } else if (nom == "MICRO" && lireNombre(arg, 0, 1, n)) {
    microCoupe = (n == 0);
  } else if (nom == "SEUIL" && lireNombre(arg, 50, 5000, n)) {
    seuilVox = n; garderUnReglage("seuil", n);
  } else if (nom == "GAIN" && lireNombre(arg, 1, 16, n)) {
    gainMicro = n; garderUnReglage("gain", n);
  } else if (nom == "BAISSE" && lireNombre(arg, 0, 100, n)) {
    musiquePendantVoix = n; garderUnReglage("baisse", n);
  } else if (nom == "LECTURE") {
    a2dp.play();
  } else if (nom == "PAUSE") {
    a2dp.pause();
  } else if (nom == "SUIVANTE") {
    a2dp.next();
  } else if (nom == "PRECEDENTE") {
    a2dp.previous();
  } else if ((nom == "GROUPE" && lireNombre(arg, 1, 255, n)) || (nom == "CANAL" && lireNombre(arg, 1, 13, n))) {
    Preferences p;
    p.begin("intercom", false);
    p.putUChar(nom == "GROUPE" ? "groupe" : "canal", (uint8_t)n);
    p.end();
    repondre("OK " + texte + " (redémarrage)");
    delay(500);
    ESP.restart();
  } else if (nom == "REDEMARRER") {
    repondre("OK REDEMARRER");
    delay(500);
    ESP.restart();
  } else {
    repondre("ERR " + texte);
    return;
  }
  repondre("OK " + texte);
}

} // namespace

void demarrerLaLiaisonAvecLAppli() {
  ordres = xQueueCreate(6, sizeof(Ordre));
  BLEDevice::init(NOM_BLUETOOTH);
  BLEServer* serveur = BLEDevice::createServer();
  serveur->setCallbacks(new RappelsServeur());
  BLEService* service = serveur->createService(UUID_SERVICE);
  etat = service->createCharacteristic(UUID_ETAT, BLECharacteristic::PROPERTY_READ);
  etat->setCallbacks(new RappelsEtat());
  BLECharacteristic* ordre = service->createCharacteristic(
      UUID_ORDRE, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  ordre->setCallbacks(new RappelsOrdre());
  reponse = service->createCharacteristic(UUID_REPONSE, BLECharacteristic::PROPERTY_READ);
  reponse->setValue("PRET");
  service->start();
  BLEAdvertising* annonce = BLEDevice::getAdvertising();
  annonce->addServiceUUID(UUID_SERVICE);
  annonce->setScanResponse(true);
  BLEDevice::startAdvertising();
  Serial.printf("Appli : réglages par Bluetooth LE actifs. Mémoire libre : %u octets\n", ESP.getFreeHeap());
}

void serviceDeLAppli() {
  Ordre o;
  while (ordres && xQueueReceive(ordres, &o, 0) == pdPASS) executer(String(o.texte));
}

#else
void demarrerLaLiaisonAvecLAppli() {}
void serviceDeLAppli() {}
#endif

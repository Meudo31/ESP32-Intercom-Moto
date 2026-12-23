// Liaison avec l'appli Android « Mes modules ESP32 » (Bluetooth Low Energy).
//
// Le Bluetooth classique continue de recevoir la musique ; le BLE ne sert qu'aux réglages, avec très
// peu d'échanges pour ne pas gêner la musique ni l'intercom (pas de flux continu) :
//
// Service 1c0e0001-6b7a-4c1e-9f3d-2a5b8c7d9e01
//   …0002 ETAT  (lecture)  JSON de l'état, lu par l'appli une fois par seconde (lecture longue : aucun
//                          souci de taille de MTU, rien ne s'accumule dans une file si le téléphone
//                          ralentit) :
//                          {"m":"intercom","n":nom,"fw":version,"vol":60,"mic":1 (0 = coupé),"niv":niveau micro,
//                           "em":1 si en émission,"voix":1 si l'autre parle,"tel":1 téléphone connecté,
//                           "lec":1 musique en lecture,"env":paquets envoyés,"rec":reçus,"per":perdus,
//                           "seuil":500,"gain":4,"baisse":20,"grp":42,"canal":1,"ram":mémoire libre}
//   …0003 ORDRE (écriture) une commande texte :
//                          VOLUME n (0-100) · MICRO 0|1 · SEUIL n (50-5000) · GAIN n (1-16) · BAISSE n (0-100)
//                          LECTURE · PAUSE · SUIVANTE · PRECEDENTE
//                          GROUPE n (1-255) · CANAL n (1-13) : gardés puis redémarrage (ESP-NOW repart avec)
//                          REDEMARRER
//   …0004 REPONSE (lecture) résultat de la dernière commande : « OK VOLUME 70 » ou « ERR … »
//
// Tous les réglages sont gardés en mémoire (NVS) et passent avant les valeurs de config.h.
#pragma once

// 0 = pas de Bluetooth Low Energy (si la mémoire libre descend trop bas au démarrage)
#ifndef REGLAGES_PAR_APPLI
#define REGLAGES_PAR_APPLI 1
#endif

#define VERSION_INTERCOM "3.1"

void demarrerLaLiaisonAvecLAppli();
void serviceDeLAppli();   // à appeler dans loop() : exécute les commandes reçues

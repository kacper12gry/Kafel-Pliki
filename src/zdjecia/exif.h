#pragma once

#include <QByteArray>
#include <QVariantMap>

// Nagłówek Exif w pliku JPEG, bez zewnętrznych bibliotek. Obraz nigdy nie jest dekodowany ani kompresowany od nowa.
namespace Exif {
// { taken, camera, lens, exposure, aperture, iso, focal, orientation (1–8), located } – tylko to, co jest w pliku
QVariantMap read(const QByteArray &jpeg);
// Obrót zapisany w nagłówku: quarters ćwierćobrotów w prawo. Reszta pliku zostaje bajt w bajt. false – nie da się, plik bez zmian.
bool turn(QByteArray *jpeg, int quarters);
int turned(int orientation, int quarters);
}

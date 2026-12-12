// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "base/startupdiagnostics.h"

#include "math/units/units.h"
#include "math/units/unitprovenance.h"

#include "base/unicodechars.h"
#include "math/units/unitdisplayoptions.h"
#include "math/hmath.h"
#include "base/mathdsl.h"
#include "math/quantity.h"
#include "math/rational.h"

#include <QMutex>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <array>
#include <unordered_map>

/*
    - Source #1:
        The International System of Units - 9th edition (2019)
        Bureau International des Poids et Mesures
        Published in May 2019 - Revised in August 2025
        https://doi.org/10.59161/AUEZ1291

    - Source #2:
        SI Reference Point
        Bureau International des Poids et Mesures
        https://si-digital-framework.org/SI/units

    - Source #3:
        The Unified Code for Units of Measure
        Regenstrief Institute, Inc. and the UCUM Organization
        Version: 2.2 | Revision: N/A | Date: 2024-06-17
        https://ucum.org/ucum

    - Source #4:
        https://www.nist.gov/system/files/documents/2025/12/30/appc-26-HB44-20251222.pdf

    - Source #5:
        https://qudt.org/vocab/unit/

    - Source #6:
        The International System of Units - 8th edition (2006)
        Bureau International des Poids et Mesures
        Table 9: Non-SI units associated with the CGS and the CGS-Gaussian
        system of units
*/

namespace UnitText {
    inline constexpr QStringView NewtonMetre{u"newton metre", 12};
    inline constexpr QStringView WattSecond{u"watt second", 11};
    inline constexpr QStringView VoltSquaredAmpere{u"volt² ampere", 12};
    inline constexpr QStringView JoulePerSquareMetre{u"joule / metre²", 14};
    inline constexpr QStringView JoulePerCubicMetre{u"joule / metre³", 14};
} // namespace UnitText

namespace UnitName {
    inline const QString Acre = QStringLiteral("acre");
    inline const QString Ampere = QStringLiteral("ampere");
    inline const QString Angstrom = QStringLiteral("angstrom");
    inline const QString Arcminute = QStringLiteral("arcminute");
    inline const QString Arcsecond = QStringLiteral("arcsecond");
    inline const QString Milliarcsecond = QStringLiteral("milliarcsecond");
    inline const QString Microarcsecond = QStringLiteral("microarcsecond");
    inline const QString AstronomicalUnit = QStringLiteral("astronomical_unit");
    inline const QString Atmosphere = QStringLiteral("atmosphere");
    inline const QString AtomicMassUnit = QStringLiteral("atomic_mass_unit");
    inline const QString Bar = QStringLiteral("bar");
    inline const QString Becquerel = QStringLiteral("becquerel");
    inline const QString Bit = QStringLiteral("bit");
    inline const QString BritishThermalUnit = QStringLiteral("british_thermal_unit");
    inline const QString Byte = QStringLiteral("byte");
    inline const QString Calorie = QStringLiteral("calorie");
    inline const QString Candela = QStringLiteral("candela");
    inline const QString Carat = QStringLiteral("carat");
    inline const QString Coulomb = QStringLiteral("coulomb");
    inline const QString CubicMetre = QStringLiteral("cubic_metre");
    inline const QString CubicMillimetre = QStringLiteral("cubic_millimetre");
    inline const QString CubicCentimetre = QStringLiteral("cubic_centimetre");
    inline const QString CubicDecimetre = QStringLiteral("cubic_decimetre");
    inline const QString CubicKilometre = QStringLiteral("cubic_kilometre");
    inline const QString SquareMillimetre = QStringLiteral("square_millimetre");
    inline const QString SquareKilometre = QStringLiteral("square_kilometre");
    inline const QString Cup = QStringLiteral("cup");
    inline const QString CupImp = QStringLiteral("cup_imp");
    inline const QString CupJp = QStringLiteral("cup_jp");
    inline const QString CupUs = QStringLiteral("cup_us");
    inline const QString Dalton = QStringLiteral("dalton");
    inline const QString Day = QStringLiteral("day");
    inline const QString Degree = QStringLiteral("degree");
    inline const QString DegreeCelsius = QStringLiteral("degree_celsius");
    inline const QString DegreeFahrenheit = QStringLiteral("degree_fahrenheit");
    inline const QString Electronvolt = QStringLiteral("electronvolt");
    inline const QString Farad = QStringLiteral("farad");
    inline const QString Fathom = QStringLiteral("fathom");
    inline const QString FluidOunceImp = QStringLiteral("fluid_ounce_imp");
    inline const QString FluidOunceUs = QStringLiteral("fluid_ounce_us");
    inline const QString FluidDramImp = QStringLiteral("fluid_dram_imp");
    inline const QString FluidDramUs = QStringLiteral("fluid_dram_us");
    inline const QString Foot = QStringLiteral("foot");
    inline const QString SquareFoot = QStringLiteral("square_foot");
    inline const QString CubicFoot = QStringLiteral("cubic_foot");
    inline const QString Furlong = QStringLiteral("furlong");
    inline const QString GallonImp = QStringLiteral("gallon_imp");
    inline const QString GallonUs = QStringLiteral("gallon_us");
    inline const QString GillImp = QStringLiteral("gill_imp");
    inline const QString GillUs = QStringLiteral("gill_us");
    inline const QString Gradian = QStringLiteral("gradian");
    inline const QString Grain = QStringLiteral("grain");
    inline const QString Gram = QStringLiteral("gram");
    inline const QString Gray = QStringLiteral("gray");
    inline const QString Hartley = QStringLiteral("hartley");
    inline const QString HartreeEnergyUnit = QStringLiteral("hartree_energy_unit");
    inline const QString Hectare = QStringLiteral("hectare");
    inline const QString Henry = QStringLiteral("henry");
    inline const QString Hertz = QStringLiteral("hertz");
    inline const QString Horsepower = QStringLiteral("horsepower");
    inline const QString Hour = QStringLiteral("hour");
    inline const QString Inch = QStringLiteral("inch");
    inline const QString SquareInch = QStringLiteral("square_inch");
    inline const QString CubicInch = QStringLiteral("cubic_inch");
    inline const QString Joule = QStringLiteral("joule");
    inline const QString Kilocalorie = QStringLiteral("kilocalorie");
    inline const QString Karat = QStringLiteral("karat");
    inline const QString Katal = QStringLiteral("katal");
    inline const QString Kelvin = QStringLiteral("kelvin");
    inline const QString Kilogram = QStringLiteral("kilogram");
    inline const QString Knot = QStringLiteral("knot");
    inline const QString Lightminute = QStringLiteral("lightminute");
    inline const QString Lightsecond = QStringLiteral("lightsecond");
    inline const QString Lightyear = QStringLiteral("lightyear");
    inline const QString Litre = QStringLiteral("litre");
    inline const QString LongTon = QStringLiteral("long_ton");
    inline const QString Lumen = QStringLiteral("lumen");
    inline const QString Lux = QStringLiteral("lux");
    inline const QString Metre = QStringLiteral("metre");
    inline const QString Mile = QStringLiteral("mile");
    inline const QString SquareMile = QStringLiteral("square_mile");
    inline const QString CubicMile = QStringLiteral("cubic_mile");
    inline const QString MilePerHour = QStringLiteral("mile_per_hour");
    inline const QString MilePerGallonUs = QStringLiteral("mile_per_gallon_us");
    inline const QString MilePerGallonImp = QStringLiteral("mile_per_gallon_imp");
    inline const QString LitrePer100Km = QStringLiteral("litre_per_100km");
    inline const QString KilometrePerHour = QStringLiteral("kilometre_per_hour");
    inline const QString Minute = QStringLiteral("minute");
    inline const QString Mole = QStringLiteral("mole");
    inline const QString Nat = QStringLiteral("nat");
    inline const QString NauticalMile = QStringLiteral("nautical_mile");
    inline const QString Newton = QStringLiteral("newton");
    inline const QString Ohm = QStringLiteral("ohm");
    inline const QString Ounce = QStringLiteral("ounce");
    inline const QString Parsec = QStringLiteral("parsec");
    inline const QString Pascal = QStringLiteral("pascal");
    inline const QString PintImp = QStringLiteral("pint_imp");
    inline const QString PintUs = QStringLiteral("pint_us");
    inline const QString Pound = QStringLiteral("pound");
    inline const QString PoundsPerSqinch = QStringLiteral("pounds_per_sqinch");
    inline const QString QuartImp = QStringLiteral("quart_imp");
    inline const QString QuartUs = QStringLiteral("quart_us");
    inline const QString BarrelOil = QStringLiteral("barrel_oil");
    inline const QString BarrelBeerUs = QStringLiteral("barrel_beer_us");
    inline const QString Radian = QStringLiteral("radian");
    inline const QString Rod = QStringLiteral("rod");
    inline const QString SquareYard = QStringLiteral("square_yard");
    inline const QString CubicYard = QStringLiteral("cubic_yard");
    inline const QString Second = QStringLiteral("second");
    inline const QString ShortTon = QStringLiteral("short_ton");
    inline const QString Stone = QStringLiteral("stone");
    inline const QString Siemens = QStringLiteral("siemens");
    inline const QString Sievert = QStringLiteral("sievert");
    inline const QString SquareMetre = QStringLiteral("square_metre");
    inline const QString Steradian = QStringLiteral("steradian");
    inline const QString Tablespoon = QStringLiteral("tablespoon");
    inline const QString TablespoonAu = QStringLiteral("tablespoon_au");
    inline const QString TablespoonImp = QStringLiteral("tablespoon_imp");
    inline const QString TablespoonUs = QStringLiteral("tablespoon_us");
    inline const QString DessertSpoon = QStringLiteral("dessert_spoon");
    inline const QString Teaspoon = QStringLiteral("teaspoon");
    inline const QString TeaspoonImp = QStringLiteral("teaspoon_imp");
    inline const QString TeaspoonUs = QStringLiteral("teaspoon_us");
    inline const QString Tesla = QStringLiteral("tesla");
    inline const QString Tonne = QStringLiteral("tonne");
    inline const QString Torr = QStringLiteral("torr");
    inline const QString Turn = QStringLiteral("turn");
    inline const QString Revolution = QStringLiteral("revolution");
    inline const QString RevolutionPerMinute = QStringLiteral("revolution_per_minute");
    inline const QString Volt = QStringLiteral("volt");
    inline const QString Watt = QStringLiteral("watt");
    inline const QString KilowattHour = QStringLiteral("kilowatt_hour");
    inline const QString WattHour = QStringLiteral("watt_hour");
    inline const QString AmpereHour = QStringLiteral("ampere_hour");
    inline const QString VoltAmpere = QStringLiteral("volt_ampere");
    inline const QString VoltAmpereReactive = QStringLiteral("volt_ampere_reactive");
    inline const QString MillimetreOfMercury = QStringLiteral("millimetre_of_mercury");
    inline const QString Quad = QStringLiteral("quad");
    inline const QString Weber = QStringLiteral("weber");
    inline const QString Week = QStringLiteral("week");
    inline const QString Yard = QStringLiteral("yard");
    inline const QString CenturyJulian = QStringLiteral("century_julian");
    inline const QString YearJulian = QStringLiteral("year_julian");
    inline const QString YearSidereal = QStringLiteral("year_sidereal");
    inline const QString YearTropical = QStringLiteral("year_tropical");
    inline const QString Dyne = QStringLiteral("dyne");
    inline const QString Erg = QStringLiteral("erg");
    inline const QString Barye = QStringLiteral("barye");
    inline const QString Poise = QStringLiteral("poise");
    inline const QString Stokes = QStringLiteral("stokes");
    // The unit is the gal. Its long name avoids a mix-up with gallons.
    inline const QString Galileo = QStringLiteral("galileo");
    inline const QString Gauss = QStringLiteral("gauss");
    inline const QString Maxwell = QStringLiteral("maxwell");
    inline const QString Oersted = QStringLiteral("oersted");
} // namespace UnitName

namespace UnitSymbol {
    inline const QString Acre = QStringLiteral("ac");
    inline const QString Ampere = QStringLiteral("A");
    inline const QString Angstrom = QStringLiteral("Å");
    inline const QString Arcminute = QStringLiteral("′");
    inline const QString Arcsecond = QStringLiteral("″");
    inline const QString Milliarcsecond = QStringLiteral("mas");
    inline const QString Microarcsecond = QStringLiteral("µas");
    inline const QString AstronomicalUnit = QStringLiteral("au");
    inline const QString Atmosphere = QStringLiteral("atm");
    inline const QString AtomicMassUnit = QStringLiteral("u");
    inline const QString Bar = QStringLiteral("bar");
    inline const QString Becquerel = QStringLiteral("Bq");
    inline const QString Bit = QStringLiteral("b");
    inline const QString BritishThermalUnit = QStringLiteral("Btu");
    inline const QString Byte = QStringLiteral("B");
    inline const QString Calorie = QStringLiteral("cal");
    inline const QString Candela = QStringLiteral("cd");
    inline const QString Carat = QStringLiteral("ct");
    inline const QString Coulomb = QStringLiteral("C");
    inline const QString CubicMetre = QStringLiteral("m³");
    inline const QString CubicMillimetre = QStringLiteral("mm³");
    inline const QString CubicCentimetre = QStringLiteral("cm³");
    inline const QString CubicDecimetre = QStringLiteral("dm³");
    inline const QString CubicKilometre = QStringLiteral("km³");
    inline const QString SquareMillimetre = QStringLiteral("mm²");
    inline const QString SquareKilometre = QStringLiteral("km²");
    inline const QString Cup = QStringLiteral("cup");
    inline const QString CupImp = QStringLiteral("cup_imp");
    inline const QString CupJp = QStringLiteral("cup_jp");
    inline const QString CupUs = QStringLiteral("cup_us");
    inline const QString Dalton = QStringLiteral("Da");
    inline const QString Day = QStringLiteral("d");
    inline const QString Degree = QStringLiteral("°");
    inline const QString DegreeCelsius = QStringLiteral("°C");
    inline const QString DegreeFahrenheit = QStringLiteral("°F");
    inline const QString Electronvolt = QStringLiteral("eV");
    inline const QString Farad = QStringLiteral("F");
    inline const QString Fathom = QStringLiteral("fathom"); // Source #5
    inline const QString FluidOunceImp = QStringLiteral("floz_imp");
    inline const QString FluidOunceUs = QStringLiteral("floz_us");
    inline const QString FluidDramImp = QStringLiteral("fldr_imp");
    inline const QString FluidDramUs = QStringLiteral("fldr_us");
    inline const QString Foot = QStringLiteral("ft");
    inline const QString SquareFoot = QStringLiteral("ft²");
    inline const QString CubicFoot = QStringLiteral("ft³");
    inline const QString Furlong = QStringLiteral("fur"); // Source #4
    inline const QString GallonImp = QStringLiteral("gal_imp");
    inline const QString GallonUs = QStringLiteral("gal_us");
    inline const QString GillImp = QStringLiteral("gill_imp");
    inline const QString GillUs = QStringLiteral("gill_us");
    inline const QString Gradian = QStringLiteral("gon");
    inline const QString Grain = QStringLiteral("gr");
    inline const QString Gram = QStringLiteral("g");
    inline const QString Gray = QStringLiteral("Gy");
    inline const QString Hartley = QStringLiteral("Hart");
    inline const QString HartreeEnergyUnit = QStringLiteral("Eh");
    inline const QString Hectare = QStringLiteral("ha");
    inline const QString Henry = QStringLiteral("H");
    inline const QString Hertz = QStringLiteral("Hz");
    inline const QString Horsepower = QStringLiteral("hp");
    inline const QString Hour = QStringLiteral("h");
    inline const QString Inch = MathDsl::TransOpAl1;
    inline const QString SquareInch = QStringLiteral("in²");
    inline const QString CubicInch = QStringLiteral("in³");
    inline const QString Joule = QStringLiteral("J");
    inline const QString Kilocalorie = QStringLiteral("kcal");
    inline const QString Karat = QStringLiteral("Kt");
    inline const QString Katal = QStringLiteral("kat");
    inline const QString Kelvin = QStringLiteral("K");
    inline const QString Kilogram = QStringLiteral("kg");
    inline const QString Knot = QStringLiteral("kn");
    inline const QString Lightminute = QStringLiteral("lmin");
    inline const QString Lightsecond = QStringLiteral("ls");
    inline const QString Lightyear = QStringLiteral("ly");
    inline const QString Litre = QStringLiteral("L");
    inline const QString LongTon = QStringLiteral("long_ton");
    inline const QString Lumen = QStringLiteral("lm");
    inline const QString Lux = QStringLiteral("lx");
    inline const QString Metre = QStringLiteral("m");
    inline const QString Mile = QStringLiteral("mi");
    inline const QString SquareMile = QStringLiteral("mi²");
    inline const QString CubicMile = QStringLiteral("mi³");
    inline const QString MilePerHour = QStringLiteral("mph");
    inline const QString MilePerGallonUs = QStringLiteral("mpg_us");
    inline const QString MilePerGallonImp = QStringLiteral("mpg_imp");
    inline const QString LitrePer100Km = QStringLiteral("L100km");
    inline const QString KilometrePerHour = QStringLiteral("kph");
    inline const QString Minute = QStringLiteral("min");
    inline const QString Mole = QStringLiteral("mol");
    inline const QString Nat = QStringLiteral("nat");
    inline const QString NauticalMile = QStringLiteral("nmi");
    inline const QString Newton = QStringLiteral("N");
    inline const QString Ohm = QStringLiteral("Ω");
    inline const QString Ounce = QStringLiteral("oz");
    inline const QString Parsec = QStringLiteral("pc");
    inline const QString Pascal = QStringLiteral("Pa");
    inline const QString PintImp = QStringLiteral("pt_imp");
    inline const QString PintUs = QStringLiteral("pt_us");
    inline const QString Pound = QStringLiteral("lb");
    inline const QString PoundsPerSqinch = QStringLiteral("psi");
    inline const QString QuartImp = QStringLiteral("qt_imp");
    inline const QString QuartUs = QStringLiteral("qt_us");
    inline const QString BarrelOil = QStringLiteral("bbl_oil");
    inline const QString BarrelBeerUs = QStringLiteral("bbl_beer");
    inline const QString Radian = QStringLiteral("rad");
    inline const QString Rod = QStringLiteral("rd");  // Source #4
    inline const QString SquareYard = QStringLiteral("yd²");
    inline const QString CubicYard = QStringLiteral("yd³");
    inline const QString Second = QStringLiteral("s");
    inline const QString ShortTon = QStringLiteral("tn"); // Source #4
    inline const QString Stone = QStringLiteral("st");
    inline const QString Siemens = QStringLiteral("S");
    inline const QString Sievert = QStringLiteral("Sv");
    inline const QString SquareMetre = QStringLiteral("m²");
    inline const QString Steradian = QStringLiteral("sr");
    inline const QString Tablespoon = QStringLiteral("tbsp");
    inline const QString TablespoonAu = QStringLiteral("tbsp_au");
    inline const QString TablespoonImp = QStringLiteral("tbsp_imp");
    inline const QString TablespoonUs = QStringLiteral("tbsp_us");
    inline const QString DessertSpoon = QStringLiteral("dsp");
    inline const QString Teaspoon = QStringLiteral("tsp");
    inline const QString TeaspoonImp = QStringLiteral("tsp_imp");
    inline const QString TeaspoonUs = QStringLiteral("tsp_us");
    inline const QString Tesla = QStringLiteral("T");
    inline const QString Tonne = QStringLiteral("t");
    inline const QString Torr = QStringLiteral("Torr");
    inline const QString Turn = QStringLiteral("tr");
    inline const QString Revolution = QStringLiteral("rev");
    inline const QString RevolutionPerMinute = QStringLiteral("rpm");
    inline const QString Volt = QStringLiteral("V");
    inline const QString Watt = QStringLiteral("W");
    inline const QString KilowattHour = QStringLiteral("kWh");
    inline const QString WattHour = QStringLiteral("Wh");
    inline const QString AmpereHour = QStringLiteral("Ah");
    inline const QString VoltAmpere = QStringLiteral("VA");
    inline const QString VoltAmpereReactive = QStringLiteral("var");
    inline const QString MillimetreOfMercury = QStringLiteral("mmHg");
    inline const QString Quad = QStringLiteral("quad");
    inline const QString Weber = QStringLiteral("Wb");
    inline const QString Week = QStringLiteral("wk");
    inline const QString Yard = QStringLiteral("yd");
    inline const QString CenturyJulian = QStringLiteral("cy_jul");
    inline const QString YearJulian = QStringLiteral("a_jul");
    inline const QString YearSidereal = QStringLiteral("a_sid");
    inline const QString YearTropical = QStringLiteral("a_trop");
    inline const QString Dyne = QStringLiteral("dyn");
    inline const QString Erg = QStringLiteral("erg");
    inline const QString Barye = QStringLiteral("Ba");
    inline const QString Poise = QStringLiteral("P");
    inline const QString Stokes = QStringLiteral("St");
    inline const QString Galileo = QStringLiteral("Gal");
    inline const QString Gauss = QStringLiteral("G");
    inline const QString Maxwell = QStringLiteral("Mx");
    inline const QString Oersted = QStringLiteral("Oe");
} // namespace UnitSymbol

namespace UnitAltSymbol {
    inline const QString Arcminute = QStringLiteral("arcmin");
    inline const QString Arcsecond = QStringLiteral("arcsec");
    inline const QString Degree1 = QStringLiteral("deg");
    inline const QString Degree2 = QStringLiteral("˚");
    inline const QString DegreeCelsius1 = QStringLiteral("ºC");
    inline const QString DegreeCelsius2 = QStringLiteral("oC");
    inline const QString DegreeCelsius3 = QStringLiteral("degC");
    inline const QString DegreeCelsius4 = QStringLiteral("Cel");
    inline const QString DegreeCelsius5 = QStringLiteral("˚C");
    inline const QString DegreeFahrenheit1 = QStringLiteral("ºF");
    inline const QString DegreeFahrenheit2 = QStringLiteral("oF");
    inline const QString DegreeFahrenheit3 = QStringLiteral("degF");
    inline const QString DegreeFahrenheit4 = QStringLiteral("Fah");
    inline const QString DegreeFahrenheit5 = QStringLiteral("˚F");
    inline const QString MicroarcsecondAscii = QStringLiteral("uas");
    inline const QString CubicCentimetre = QStringLiteral("cc");
    inline const QString Litre = QStringLiteral("l");
    inline const QString Turn = QStringLiteral("pla");
} // namespace UnitAltSymbol

struct UnitRegistry;

namespace {
char s_runtimeAngleModeForUnits = 'r';

QString composeAnglePerSecondUnitName(const QString& angleUnitName)
{
    const QString secondName = unitName(UnitId::Second);
    if (runtimeUnitNegativeExponentStyle() == UnitDisplay::NegativeExponentSuperscript) {
        return angleUnitName + QLatin1Char(' ')
               + secondName
               + QString(MathDsl::PowNeg)
               + QString(MathDsl::Pow1);
    }
    return angleUnitName + QStringLiteral(" / ") + secondName;
}

QString toSuperscriptExponent(int exponent)
{
    QString result;
    if (exponent < 0)
        result += MathDsl::PowNeg;
    for (const QChar& digit : QString::number(qAbs(exponent)))
        result += MathDsl::asciiDigitToSuperscript(digit);
    return result;
}

int parseTrailingExponent(const QString& factor, int* exponentStart, bool* ok)
{
    *ok = false;
    *exponentStart = factor.size();
    if (factor.isEmpty())
        return 0;

    int suffixStart = factor.size();
    while (suffixStart > 0) {
        const QChar ch = factor.at(suffixStart - 1);
        if (!MathDsl::isSuperscriptDigit(ch) && !MathDsl::isSuperscriptSign(ch))
            break;
        --suffixStart;
    }
    if (suffixStart < factor.size()) {
        bool negative = false;
        int pos = suffixStart;
        if (factor.at(pos) == MathDsl::PowNeg || factor.at(pos) == MathDsl::PowPos) {
            negative = factor.at(pos) == MathDsl::PowNeg;
            ++pos;
        }
        if (pos >= factor.size())
            return 0;

        QString asciiDigits;
        for (; pos < factor.size(); ++pos) {
            const QChar ascii = MathDsl::superscriptDigitToAscii(factor.at(pos));
            if (ascii.isNull())
                return 0;
            asciiDigits += ascii;
        }
        bool intOk = false;
        const int value = asciiDigits.toInt(&intOk);
        if (!intOk)
            return 0;
        *ok = true;
        *exponentStart = suffixStart;
        return negative ? -value : value;
    }

    const int caret = factor.lastIndexOf(MathDsl::PowOp);
    if (caret >= 0 && caret + 1 < factor.size()) {
        const QString expText = factor.mid(caret + 1).trimmed();
        bool intOk = false;
        const int value = expText.toInt(&intOk);
        if (intOk) {
            *ok = true;
            *exponentStart = caret;
            return value;
        }
    }

    return 0;
}

QString negateUnitFactorExponent(const QString& factor)
{
    const QString trimmed = factor.trimmed();
    if (trimmed.isEmpty())
        return trimmed;

    int exponentStart = trimmed.size();
    bool hasExponent = false;
    const int exponent = parseTrailingExponent(trimmed, &exponentStart, &hasExponent);
    if (hasExponent)
        return trimmed.left(exponentStart) + toSuperscriptExponent(-exponent);
    return trimmed + toSuperscriptExponent(-1);
}

QString applySuperscriptStyleToUnitName(QString unitName)
{
    if (!unitName.contains(MathDsl::DivOp))
        return unitName;

    QStringList parts = unitName.split(MathDsl::DivOp);
    if (parts.isEmpty())
        return unitName;

    QString normalized = parts.takeFirst().trimmed();
    for (QString denominator : parts) {
        denominator = denominator.trimmed();
        if (denominator.startsWith(MathDsl::GroupStart)
            && denominator.endsWith(MathDsl::GroupEnd)
            && denominator.size() > 2)
        {
            denominator = denominator.mid(1, denominator.size() - 2).trimmed();
        }

        const QStringList factors = denominator.split(
            QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        for (const QString& rawFactor : factors) {
            const QString negated = negateUnitFactorExponent(rawFactor);
            if (negated.isEmpty())
                continue;
            if (!normalized.isEmpty())
                normalized += QLatin1Char(' ');
            normalized += negated;
        }
    }

    return normalized;
}
    const UnitRegistry& s_unitRegistry();
    QHash<QMap<UnitQuantity, Rational>, Unit> s_canonicalMatchLookup();

    enum class UnitFamily {
        SiBase,
        SiDerived,
        SiAccepted,
        // CGS units are only shown when the user asks for them. They are
        // never picked automatically for a result.
        Cgs,
        Other
    };

    struct UnitAliasSpec {
        UnitId id;
        QString longName;
        QString localized;
        QString shortName;
        QString alternateShortName;
        int prefixPolicy;
        bool planeAngle;
    };

    struct AffineDefinition {
        // Affine conversion handlers only transform numeric offsets/scales.
        // Unit dimensions for identifiers still come from UnitSpec::linearValue
        // (e.g. degree_celsius/degree_fahrenheit use Units::kelvin).
        HNumber (*toBase)(const HNumber&) = nullptr;
        HNumber (*fromBase)(const HNumber&) = nullptr;
    };

    struct UnitSpec {
        QString name;
        const char* localized = "";
        QString symbol;
        QList<QString> aliases;
        UnitFamily family;
        QList<UnitQuantity> quantities;
        int prefixPolicy;
        const Quantity (*linearValue)();
        AffineDefinition affine = {};
        // The symbol only matches with its exact case. Case-folded lookups
        // keep resolving to the older unit (g is gram, st is stone).
        bool exactCaseSymbol = false;
    };

    using PrefixSpec = UnitPrefixSpec;
} // namespace

HNumber s_celsiusToKelvin(const HNumber& c);
HNumber s_kelvinToCelsius(const HNumber& k);
HNumber s_fahrenheitToKelvin(const HNumber& f);
HNumber s_kelvinToFahrenheit(const HNumber& k);
const Quantity s_hartreeEnergyUnit();

const QHash<UnitId, UnitSpec>& s_unitSpecs()
{
    // Single source of truth for built-in units.
    // See Sources at top of this file.
    static const QHash<UnitId, UnitSpec> specs = {
        // SI base units
        {UnitId::Second, UnitSpec{UnitName::Second, QT_TRANSLATE_NOOP("Editor", "second"), UnitSymbol::Second, {}, UnitFamily::SiBase, {UnitQuantity::Time}, EngineeringSiPrefixes, &Units::second}},
        {UnitId::Metre, UnitSpec{UnitName::Metre, QT_TRANSLATE_NOOP("Editor", "metre"), UnitSymbol::Metre, {}, UnitFamily::SiBase, {UnitQuantity::Length}, EngineeringSiPrefixes | SmallSiPrefixes, &Units::metre}},
        {UnitId::Kilogram, UnitSpec{UnitName::Kilogram, QT_TRANSLATE_NOOP("Editor", "kilogram"), UnitSymbol::Kilogram, {}, UnitFamily::SiBase, {UnitQuantity::Mass}, NoPrefixes, &Units::kilogram}},
        {UnitId::Ampere, UnitSpec{UnitName::Ampere, "Ampere", UnitSymbol::Ampere, {}, UnitFamily::SiBase, {UnitQuantity::ElectricCurrent}, EngineeringSiPrefixes, &Units::ampere}},
        {UnitId::Kelvin, UnitSpec{UnitName::Kelvin, "Kelvin", UnitSymbol::Kelvin, {}, UnitFamily::SiBase, {UnitQuantity::ThermodynamicTemperature}, EngineeringSiPrefixes, &Units::kelvin}},
        {UnitId::Mole, UnitSpec{UnitName::Mole, QT_TRANSLATE_NOOP("Editor", "mole"), UnitSymbol::Mole, {}, UnitFamily::SiBase, {UnitQuantity::AmountOfSubstance}, EngineeringSiPrefixes, &Units::mole}},
        {UnitId::Candela, UnitSpec{UnitName::Candela, "candela", UnitSymbol::Candela, {}, UnitFamily::SiBase, {UnitQuantity::LuminousIntensity}, EngineeringSiPrefixes, &Units::candela}},
        // SI derived units
        {UnitId::Radian, UnitSpec{UnitName::Radian, QT_TRANSLATE_NOOP("Editor", "radian"), UnitSymbol::Radian, {}, UnitFamily::SiDerived, {UnitQuantity::PlaneAngle}, EngineeringSiPrefixes, &Units::radian}},
        {UnitId::Steradian, UnitSpec{UnitName::Steradian, QT_TRANSLATE_NOOP("Editor", "steradian"), UnitSymbol::Steradian, {}, UnitFamily::SiDerived, {UnitQuantity::SolidAngle}, EngineeringSiPrefixes, &Units::steradian}},
        {UnitId::Hertz, UnitSpec{UnitName::Hertz, "Hertz", UnitSymbol::Hertz, {}, UnitFamily::SiDerived, {UnitQuantity::Frequency}, EngineeringSiPrefixes, &Units::hertz}},
        {UnitId::Newton, UnitSpec{UnitName::Newton, "Newton", UnitSymbol::Newton, {}, UnitFamily::SiDerived, {UnitQuantity::Force}, EngineeringSiPrefixes | SmallPositiveSiPrefixes, &Units::newton}},
        {UnitId::Pascal, UnitSpec{UnitName::Pascal, "Pascal", UnitSymbol::Pascal, {}, UnitFamily::SiDerived, {UnitQuantity::Pressure, UnitQuantity::Stress}, EngineeringSiPrefixes | SmallPositiveSiPrefixes, &Units::pascal}},
        {UnitId::Joule, UnitSpec{UnitName::Joule, "Joule", UnitSymbol::Joule, {}, UnitFamily::SiDerived, {UnitQuantity::Energy, UnitQuantity::Work, UnitQuantity::AmountOfHeat}, EngineeringSiPrefixes, &Units::joule}},
        {UnitId::Watt, UnitSpec{UnitName::Watt, "Watt", UnitSymbol::Watt, {}, UnitFamily::SiDerived, {UnitQuantity::Power, UnitQuantity::RadiantFlux}, EngineeringSiPrefixes, &Units::watt}},
        {UnitId::Coulomb, UnitSpec{UnitName::Coulomb, "Coulomb", UnitSymbol::Coulomb, {}, UnitFamily::SiDerived, {UnitQuantity::ElectricCharge}, EngineeringSiPrefixes, &Units::coulomb}},
        {UnitId::Volt, UnitSpec{UnitName::Volt, "Volt", UnitSymbol::Volt, {}, UnitFamily::SiDerived, {UnitQuantity::ElectricPotentialDifference}, EngineeringSiPrefixes, &Units::volt}},
        {UnitId::Farad, UnitSpec{UnitName::Farad, "Farad", UnitSymbol::Farad, {}, UnitFamily::SiDerived, {UnitQuantity::Capacitance}, EngineeringSiPrefixes, &Units::farad}},
        {UnitId::Ohm, UnitSpec{UnitName::Ohm, "Ohm", UnitSymbol::Ohm, {}, UnitFamily::SiDerived, {UnitQuantity::ElectricResistance}, EngineeringSiPrefixes, &Units::ohm}},
        {UnitId::Siemens, UnitSpec{UnitName::Siemens, "Siemens", UnitSymbol::Siemens, {}, UnitFamily::SiDerived, {UnitQuantity::ElectricConductance}, EngineeringSiPrefixes, &Units::siemens}},
        {UnitId::Weber, UnitSpec{UnitName::Weber, "Weber", UnitSymbol::Weber, {}, UnitFamily::SiDerived, {UnitQuantity::MagneticFlux}, EngineeringSiPrefixes, &Units::weber}},
        {UnitId::Tesla, UnitSpec{UnitName::Tesla, "Tesla", UnitSymbol::Tesla, {}, UnitFamily::SiDerived, {UnitQuantity::MagneticFluxDensity}, EngineeringSiPrefixes, &Units::tesla}},
        {UnitId::Henry, UnitSpec{UnitName::Henry, "Henry", UnitSymbol::Henry, {}, UnitFamily::SiDerived, {UnitQuantity::Inductance}, EngineeringSiPrefixes, &Units::henry}},
        {UnitId::DegreeCelsius, UnitSpec{UnitName::DegreeCelsius, QT_TRANSLATE_NOOP("Editor", "degree Celsius"), UnitSymbol::DegreeCelsius, {UnitAltSymbol::DegreeCelsius1, UnitAltSymbol::DegreeCelsius2, UnitAltSymbol::DegreeCelsius3, UnitAltSymbol::DegreeCelsius4, UnitAltSymbol::DegreeCelsius5}, UnitFamily::SiAccepted, {UnitQuantity::AffineTemperature}, NoPrefixes, &Units::kelvin, {&s_celsiusToKelvin, &s_kelvinToCelsius}}},
        {UnitId::Lumen, UnitSpec{UnitName::Lumen, "lumen", UnitSymbol::Lumen, {}, UnitFamily::SiDerived, {UnitQuantity::LuminousFlux}, EngineeringSiPrefixes, &Units::lumen}},
        {UnitId::Lux, UnitSpec{UnitName::Lux, "lux", UnitSymbol::Lux, {}, UnitFamily::SiDerived, {UnitQuantity::Illuminance}, EngineeringSiPrefixes, &Units::lux}},
        {UnitId::Becquerel, UnitSpec{UnitName::Becquerel, "Becquerel", UnitSymbol::Becquerel, {}, UnitFamily::SiDerived, {UnitQuantity::ActivityReferredToARadionuclide}, EngineeringSiPrefixes, &Units::becquerel}},
        {UnitId::Gray, UnitSpec{UnitName::Gray, "Gray", UnitSymbol::Gray, {}, UnitFamily::SiDerived, {UnitQuantity::AbsorbedDose, UnitQuantity::Kerma}, EngineeringSiPrefixes, &Units::gray}},
        {UnitId::Sievert, UnitSpec{UnitName::Sievert, "sievert", UnitSymbol::Sievert, {}, UnitFamily::SiDerived, {UnitQuantity::DoseEquivalent}, EngineeringSiPrefixes, &Units::sievert}},
        {UnitId::Katal, UnitSpec{UnitName::Katal, "katal", UnitSymbol::Katal, {}, UnitFamily::SiDerived, {UnitQuantity::CatalyticActivity}, EngineeringSiPrefixes, &Units::katal}},
        {UnitId::CubicMetre, UnitSpec{UnitName::CubicMetre, QT_TRANSLATE_NOOP("Editor", "cubic metre"), UnitSymbol::CubicMetre, {}, UnitFamily::SiDerived, {UnitQuantity::Volume}, EngineeringSiPrefixes | SmallNegativeSiPrefixes, &Units::cubic_metre}},
        {UnitId::CubicMillimetre, UnitSpec{UnitName::CubicMillimetre, QT_TRANSLATE_NOOP("Editor", "cubic millimetre"), UnitSymbol::CubicMillimetre, {}, UnitFamily::SiDerived, {UnitQuantity::Volume}, NoPrefixes, &Units::cubic_millimetre}},
        {UnitId::CubicCentimetre, UnitSpec{UnitName::CubicCentimetre, QT_TRANSLATE_NOOP("Editor", "cubic centimetre"), UnitSymbol::CubicCentimetre, {UnitAltSymbol::CubicCentimetre}, UnitFamily::SiDerived, {UnitQuantity::Volume}, NoPrefixes, &Units::cubic_centimetre}},
        {UnitId::CubicDecimetre, UnitSpec{UnitName::CubicDecimetre, QT_TRANSLATE_NOOP("Editor", "cubic decimetre"), UnitSymbol::CubicDecimetre, {}, UnitFamily::SiDerived, {UnitQuantity::Volume}, NoPrefixes, &Units::cubic_decimetre}},
        {UnitId::CubicKilometre, UnitSpec{UnitName::CubicKilometre, QT_TRANSLATE_NOOP("Editor", "cubic kilometre"), UnitSymbol::CubicKilometre, {}, UnitFamily::SiDerived, {UnitQuantity::Volume}, NoPrefixes, &Units::cubic_kilometre}},
        {UnitId::SquareMillimetre, UnitSpec{UnitName::SquareMillimetre, QT_TRANSLATE_NOOP("Editor", "square millimetre"), UnitSymbol::SquareMillimetre, {}, UnitFamily::SiDerived, {UnitQuantity::Area}, NoPrefixes, &Units::square_millimetre}},
        {UnitId::SquareKilometre, UnitSpec{UnitName::SquareKilometre, QT_TRANSLATE_NOOP("Editor", "square kilometre"), UnitSymbol::SquareKilometre, {}, UnitFamily::SiDerived, {UnitQuantity::Area}, NoPrefixes, &Units::square_kilometre}},
        {UnitId::SquareMetre, UnitSpec{UnitName::SquareMetre, QT_TRANSLATE_NOOP("Editor", "square metre"), UnitSymbol::SquareMetre, {}, UnitFamily::SiDerived, {UnitQuantity::Area}, EngineeringSiPrefixes | SmallNegativeSiPrefixes, &Units::square_metre}},
        // SI-accepted units
        {UnitId::Minute, UnitSpec{UnitName::Minute, QT_TRANSLATE_NOOP("Editor", "minute"), UnitSymbol::Minute, {}, UnitFamily::SiAccepted, {UnitQuantity::Time}, NoPrefixes, &Units::minute}},
        {UnitId::Hour, UnitSpec{UnitName::Hour, QT_TRANSLATE_NOOP("Editor", "hour"), UnitSymbol::Hour, {}, UnitFamily::SiAccepted, {UnitQuantity::Time}, NoPrefixes, &Units::hour}},
        {UnitId::Day, UnitSpec{UnitName::Day, QT_TRANSLATE_NOOP("Editor", "day"), UnitSymbol::Day, {}, UnitFamily::SiAccepted, {UnitQuantity::Time}, NoPrefixes, &Units::day}},
        {UnitId::AstronomicalUnit, UnitSpec{UnitName::AstronomicalUnit, QT_TRANSLATE_NOOP("Editor", "astronomical unit"), UnitSymbol::AstronomicalUnit, {}, UnitFamily::SiAccepted, {UnitQuantity::Length}, NoPrefixes, &Units::astronomical_unit}},
        {UnitId::Degree, UnitSpec{UnitName::Degree, QT_TRANSLATE_NOOP("Editor", "degree"), UnitSymbol::Degree, {UnitAltSymbol::Degree1, UnitAltSymbol::Degree2}, UnitFamily::SiAccepted, {UnitQuantity::PlaneAngle}, NoPrefixes, &Units::degree}},
        {UnitId::Arcminute, UnitSpec{UnitName::Arcminute, QT_TRANSLATE_NOOP("Editor", "arcminute"), UnitSymbol::Arcminute, {UnitAltSymbol::Arcminute}, UnitFamily::SiAccepted, {UnitQuantity::PlaneAngle}, NoPrefixes, &Units::arcminute}},
        {UnitId::Arcsecond, UnitSpec{UnitName::Arcsecond, QT_TRANSLATE_NOOP("Editor", "arcsecond"), UnitSymbol::Arcsecond, {UnitAltSymbol::Arcsecond}, UnitFamily::SiAccepted, {UnitQuantity::PlaneAngle}, NoPrefixes, &Units::arcsecond}},
        {UnitId::Milliarcsecond, UnitSpec{UnitName::Milliarcsecond, QT_TRANSLATE_NOOP("Editor", "milliarcsecond"), UnitSymbol::Milliarcsecond, {}, UnitFamily::SiAccepted, {UnitQuantity::PlaneAngle}, NoPrefixes, &Units::milliarcsecond}},
        {UnitId::Microarcsecond, UnitSpec{UnitName::Microarcsecond, QT_TRANSLATE_NOOP("Editor", "microarcsecond"), UnitSymbol::Microarcsecond, {UnitAltSymbol::MicroarcsecondAscii}, UnitFamily::SiAccepted, {UnitQuantity::PlaneAngle}, NoPrefixes, &Units::microarcsecond}},
        {UnitId::Hectare, UnitSpec{UnitName::Hectare, QT_TRANSLATE_NOOP("Editor", "hectare"), UnitSymbol::Hectare, {}, UnitFamily::SiAccepted, {UnitQuantity::Area}, NoPrefixes, &Units::hectare}},
        {UnitId::Litre, UnitSpec{UnitName::Litre, QT_TRANSLATE_NOOP("Editor", "litre"), UnitSymbol::Litre, {UnitAltSymbol::Litre}, UnitFamily::SiAccepted, {UnitQuantity::Volume}, EngineeringSiPrefixes | SmallSiPrefixes, &Units::litre}},
        {UnitId::Tonne, UnitSpec{UnitName::Tonne, QT_TRANSLATE_NOOP("Editor", "tonne"), UnitSymbol::Tonne, {}, UnitFamily::SiAccepted, {UnitQuantity::Mass}, NoPrefixes, &Units::tonne}},
        {UnitId::Dalton, UnitSpec{UnitName::Dalton, QT_TRANSLATE_NOOP("Editor", "Dalton"), UnitSymbol::Dalton, {}, UnitFamily::SiAccepted, {UnitQuantity::Mass}, NoPrefixes, &Units::atomic_mass_unit}},
        {UnitId::Electronvolt, UnitSpec{UnitName::Electronvolt, QT_TRANSLATE_NOOP("Editor", "electronvolt"), UnitSymbol::Electronvolt, {}, UnitFamily::SiAccepted, {UnitQuantity::Energy}, EngineeringSiPrefixes, &Units::electronvolt}},

        {UnitId::Acre, UnitSpec{UnitName::Acre, "acre", UnitSymbol::Acre, {}, UnitFamily::Other, {UnitQuantity::Area}, NoPrefixes, &Units::acre}},
        {UnitId::Angstrom, UnitSpec{UnitName::Angstrom, QT_TRANSLATE_NOOP("Editor", "Angstrom"), UnitSymbol::Angstrom, {}, UnitFamily::Other, {UnitQuantity::Length}, NoPrefixes, &Units::angstrom}},
        {UnitId::Atmosphere, UnitSpec{UnitName::Atmosphere, QT_TRANSLATE_NOOP("Editor", "atmosphere"), UnitSymbol::Atmosphere, {}, UnitFamily::Other, {UnitQuantity::Pressure}, NoPrefixes, &Units::atmosphere}},
        {UnitId::AtomicMassUnit, UnitSpec{UnitName::AtomicMassUnit, QT_TRANSLATE_NOOP("Editor", "atomic mass unit"), UnitSymbol::AtomicMassUnit, {}, UnitFamily::Other, {UnitQuantity::Mass}, NoPrefixes, &Units::atomic_mass_unit}},
        {UnitId::Bar, UnitSpec{UnitName::Bar, "bar", UnitSymbol::Bar, {}, UnitFamily::Other, {UnitQuantity::Pressure}, EngineeringSiPrefixes, &Units::bar}},
        {UnitId::Bit, UnitSpec{UnitName::Bit, "bit", UnitSymbol::Bit, {}, UnitFamily::Other, {UnitQuantity::Information}, PositiveEngineeringSiPrefixes | BinaryIecPrefixes, &Units::bit}},
        {UnitId::BritishThermalUnit, UnitSpec{UnitName::BritishThermalUnit, QT_TRANSLATE_NOOP("Editor", "British thermal unit"), UnitSymbol::BritishThermalUnit, {}, UnitFamily::Other, {UnitQuantity::AmountOfHeat}, NoPrefixes, &Units::british_thermal_unit}},
        {UnitId::Byte, UnitSpec{UnitName::Byte, "byte", UnitSymbol::Byte, {}, UnitFamily::Other, {UnitQuantity::Information}, PositiveEngineeringSiPrefixes | BinaryIecPrefixes, &Units::byte}},
        {UnitId::Calorie, UnitSpec{UnitName::Calorie, QT_TRANSLATE_NOOP("Editor", "calorie"), UnitSymbol::Calorie, {}, UnitFamily::Other, {UnitQuantity::AmountOfHeat}, NoPrefixes, &Units::calorie}},
        {UnitId::Carat, UnitSpec{UnitName::Carat, QT_TRANSLATE_NOOP("Editor", "carat"), UnitSymbol::Carat, {}, UnitFamily::Other, {UnitQuantity::Mass}, NoPrefixes, &Units::carat}},
        {UnitId::Cup, UnitSpec{UnitName::Cup, QT_TRANSLATE_NOOP("Editor", "cup"), UnitSymbol::Cup, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::cup}},
        {UnitId::CupImp, UnitSpec{UnitName::CupImp, QT_TRANSLATE_NOOP("Editor", "cup (Imperial)"), UnitSymbol::CupImp, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::cup_imp}},
        {UnitId::CupJp, UnitSpec{UnitName::CupJp, QT_TRANSLATE_NOOP("Editor", "cup (Japanese)"), UnitSymbol::CupJp, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::cup_jp}},
        {UnitId::CupUs, UnitSpec{UnitName::CupUs, QT_TRANSLATE_NOOP("Editor", "cup (US)"), UnitSymbol::CupUs, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::cup_us}},
        {UnitId::DegreeFahrenheit, UnitSpec{UnitName::DegreeFahrenheit, QT_TRANSLATE_NOOP("Editor", "degree Fahrenheit"), UnitSymbol::DegreeFahrenheit, {UnitAltSymbol::DegreeFahrenheit1, UnitAltSymbol::DegreeFahrenheit2, UnitAltSymbol::DegreeFahrenheit3, UnitAltSymbol::DegreeFahrenheit4, UnitAltSymbol::DegreeFahrenheit5}, UnitFamily::Other, {UnitQuantity::AffineTemperature}, NoPrefixes, &Units::kelvin, {&s_fahrenheitToKelvin, &s_kelvinToFahrenheit}}},
        {UnitId::Fathom, UnitSpec{UnitName::Fathom, QT_TRANSLATE_NOOP("Editor", "fathom"), UnitSymbol::Fathom, {}, UnitFamily::Other, {UnitQuantity::Length}, NoPrefixes, &Units::fathom}},
        {UnitId::FluidOunceImp, UnitSpec{UnitName::FluidOunceImp, QT_TRANSLATE_NOOP("Editor", "fluid ounce (Imperial)"), UnitSymbol::FluidOunceImp, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::fluid_ounce_imp}},
        {UnitId::FluidOunceUs, UnitSpec{UnitName::FluidOunceUs, QT_TRANSLATE_NOOP("Editor", "fluid ounce (US)"), UnitSymbol::FluidOunceUs, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::fluid_ounce_us}},
        {UnitId::FluidDramImp, UnitSpec{UnitName::FluidDramImp, QT_TRANSLATE_NOOP("Editor", "fluid dram (Imperial)"), UnitSymbol::FluidDramImp, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::fluid_dram_imp}},
        {UnitId::FluidDramUs, UnitSpec{UnitName::FluidDramUs, QT_TRANSLATE_NOOP("Editor", "fluid dram (US)"), UnitSymbol::FluidDramUs, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::fluid_dram_us}},
        {UnitId::Foot, UnitSpec{UnitName::Foot, QT_TRANSLATE_NOOP("Editor", "foot"), UnitSymbol::Foot, {}, UnitFamily::Other, {UnitQuantity::Length}, NoPrefixes, &Units::foot}},
        {UnitId::SquareFoot, UnitSpec{UnitName::SquareFoot, QT_TRANSLATE_NOOP("Editor", "square foot"), UnitSymbol::SquareFoot, {}, UnitFamily::Other, {UnitQuantity::Area}, NoPrefixes, &Units::square_foot}},
        {UnitId::CubicFoot, UnitSpec{UnitName::CubicFoot, QT_TRANSLATE_NOOP("Editor", "cubic foot"), UnitSymbol::CubicFoot, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::cubic_foot}},
        {UnitId::Furlong, UnitSpec{UnitName::Furlong, "furlong", UnitSymbol::Furlong, {}, UnitFamily::Other, {UnitQuantity::Length}, NoPrefixes, &Units::furlong}},
        {UnitId::GallonImp, UnitSpec{UnitName::GallonImp, QT_TRANSLATE_NOOP("Editor", "gallon (Imperial)"), UnitSymbol::GallonImp, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::gallon_imp}},
        {UnitId::GallonUs, UnitSpec{UnitName::GallonUs, QT_TRANSLATE_NOOP("Editor", "gallon (US)"), UnitSymbol::GallonUs, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::gallon_us}},
        {UnitId::GillImp, UnitSpec{UnitName::GillImp, QT_TRANSLATE_NOOP("Editor", "gill (Imperial)"), UnitSymbol::GillImp, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::gill_imp}},
        {UnitId::GillUs, UnitSpec{UnitName::GillUs, QT_TRANSLATE_NOOP("Editor", "gill (US)"), UnitSymbol::GillUs, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::gill_us}},
        {UnitId::Gradian, UnitSpec{UnitName::Gradian, QT_TRANSLATE_NOOP("Editor", "gradian"), UnitSymbol::Gradian, {}, UnitFamily::Other, {UnitQuantity::PlaneAngle}, NoPrefixes, &Units::gradian}},
        {UnitId::Grain, UnitSpec{UnitName::Grain, QT_TRANSLATE_NOOP("Editor", "grain"), UnitSymbol::Grain, {}, UnitFamily::Other, {UnitQuantity::Mass}, NoPrefixes, &Units::grain}},
        {UnitId::Gram, UnitSpec{UnitName::Gram, QT_TRANSLATE_NOOP("Editor", "gram"), UnitSymbol::Gram, {}, UnitFamily::Other, {UnitQuantity::Mass}, EngineeringSiPrefixes | SmallSiPrefixes, &Units::gram}},
        {UnitId::Hartley, UnitSpec{UnitName::Hartley, QT_TRANSLATE_NOOP("Editor", "Hartley"), UnitSymbol::Hartley, {}, UnitFamily::Other, {UnitQuantity::Information}, NoPrefixes, &Units::hartley}},
        {UnitId::HartreeEnergyUnit, UnitSpec{UnitName::HartreeEnergyUnit, QT_TRANSLATE_NOOP("Editor", "Hartree energy unit"), UnitSymbol::HartreeEnergyUnit, {}, UnitFamily::Other, {UnitQuantity::Energy}, NoPrefixes, &s_hartreeEnergyUnit}},
        {UnitId::Horsepower, UnitSpec{UnitName::Horsepower, QT_TRANSLATE_NOOP("Editor", "horsepower"), UnitSymbol::Horsepower, {}, UnitFamily::Other, {UnitQuantity::Power}, NoPrefixes, &Units::horsepower}},
        {UnitId::Inch, UnitSpec{UnitName::Inch, QT_TRANSLATE_NOOP("Editor", "inch"), UnitSymbol::Inch, {}, UnitFamily::Other, {UnitQuantity::Length}, NoPrefixes, &Units::inch}},
        {UnitId::SquareInch, UnitSpec{UnitName::SquareInch, QT_TRANSLATE_NOOP("Editor", "square inch"), UnitSymbol::SquareInch, {}, UnitFamily::Other, {UnitQuantity::Area}, NoPrefixes, &Units::square_inch}},
        {UnitId::CubicInch, UnitSpec{UnitName::CubicInch, QT_TRANSLATE_NOOP("Editor", "cubic inch"), UnitSymbol::CubicInch, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::cubic_inch}},
        {UnitId::Karat, UnitSpec{UnitName::Karat, QT_TRANSLATE_NOOP("Editor", "karat"), UnitSymbol::Karat, {}, UnitFamily::Other, {UnitQuantity::Mass}, NoPrefixes, &Units::karat}},
        {UnitId::Knot, UnitSpec{UnitName::Knot, QT_TRANSLATE_NOOP("Editor", "knot"), UnitSymbol::Knot, {}, UnitFamily::Other, {UnitQuantity::Speed, UnitQuantity::Velocity}, NoPrefixes, &Units::knot}},
        {UnitId::Lightminute, UnitSpec{UnitName::Lightminute, QT_TRANSLATE_NOOP("Editor", "lightminute"), UnitSymbol::Lightminute, {}, UnitFamily::Other, {UnitQuantity::Length}, NoPrefixes, &Units::lightminute}},
        {UnitId::Lightsecond, UnitSpec{UnitName::Lightsecond, QT_TRANSLATE_NOOP("Editor", "lightsecond"), UnitSymbol::Lightsecond, {}, UnitFamily::Other, {UnitQuantity::Length}, NoPrefixes, &Units::lightsecond}},
        {UnitId::Lightyear, UnitSpec{UnitName::Lightyear, QT_TRANSLATE_NOOP("Editor", "lightyear"), UnitSymbol::Lightyear, {}, UnitFamily::Other, {UnitQuantity::Length}, NoPrefixes, &Units::lightyear}},
        {UnitId::LongTon, UnitSpec{UnitName::LongTon, QT_TRANSLATE_NOOP("Editor", "long ton"), UnitSymbol::LongTon, {}, UnitFamily::Other, {UnitQuantity::Mass}, NoPrefixes, &Units::long_ton}},
        {UnitId::Mile, UnitSpec{UnitName::Mile, QT_TRANSLATE_NOOP("Editor", "mile"), UnitSymbol::Mile, {}, UnitFamily::Other, {UnitQuantity::Length}, NoPrefixes, &Units::mile}},
        {UnitId::SquareMile, UnitSpec{UnitName::SquareMile, QT_TRANSLATE_NOOP("Editor", "square mile"), UnitSymbol::SquareMile, {}, UnitFamily::Other, {UnitQuantity::Area}, NoPrefixes, &Units::square_mile}},
        {UnitId::CubicMile, UnitSpec{UnitName::CubicMile, QT_TRANSLATE_NOOP("Editor", "cubic mile"), UnitSymbol::CubicMile, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::cubic_mile}},
        {UnitId::MilePerHour, UnitSpec{UnitName::MilePerHour, QT_TRANSLATE_NOOP("Editor", "mile per hour"), UnitSymbol::MilePerHour, {}, UnitFamily::Other, {UnitQuantity::Speed, UnitQuantity::Velocity}, NoPrefixes, &Units::mile_per_hour}},
        {UnitId::KilometrePerHour, UnitSpec{UnitName::KilometrePerHour, QT_TRANSLATE_NOOP("Editor", "kilometre per hour"), UnitSymbol::KilometrePerHour, {}, UnitFamily::Other, {UnitQuantity::Speed, UnitQuantity::Velocity}, NoPrefixes, &Units::kilometre_per_hour}},
        {UnitId::Nat, UnitSpec{UnitName::Nat, "nat", UnitSymbol::Nat, {}, UnitFamily::Other, {UnitQuantity::Information}, NoPrefixes, &Units::nat}},
        {UnitId::NauticalMile, UnitSpec{UnitName::NauticalMile, QT_TRANSLATE_NOOP("Editor", "nautical mile"), UnitSymbol::NauticalMile, {}, UnitFamily::Other, {UnitQuantity::Length}, NoPrefixes, &Units::nautical_mile}},
        {UnitId::Ounce, UnitSpec{UnitName::Ounce, QT_TRANSLATE_NOOP("Editor", "ounce"), UnitSymbol::Ounce, {}, UnitFamily::Other, {UnitQuantity::Mass}, NoPrefixes, &Units::ounce}},
        {UnitId::Parsec, UnitSpec{UnitName::Parsec, QT_TRANSLATE_NOOP("Editor", "parsec"), UnitSymbol::Parsec, {}, UnitFamily::Other, {UnitQuantity::Length}, PositiveEngineeringSiPrefixes, &Units::parsec}},
        {UnitId::PintImp, UnitSpec{UnitName::PintImp, QT_TRANSLATE_NOOP("Editor", "pint (Imperial)"), UnitSymbol::PintImp, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::pint_imp}},
        {UnitId::PintUs, UnitSpec{UnitName::PintUs, QT_TRANSLATE_NOOP("Editor", "pint (US)"), UnitSymbol::PintUs, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::pint_us}},
        {UnitId::Pound, UnitSpec{UnitName::Pound, QT_TRANSLATE_NOOP("Editor", "pound"), UnitSymbol::Pound, {}, UnitFamily::Other, {UnitQuantity::Mass}, NoPrefixes, &Units::pound}},
        {UnitId::PoundsPerSqinch, UnitSpec{UnitName::PoundsPerSqinch, QT_TRANSLATE_NOOP("Editor", "pounds per square inch"), UnitSymbol::PoundsPerSqinch, {}, UnitFamily::Other, {UnitQuantity::Pressure}, NoPrefixes, &Units::pounds_per_sqinch}},
        {UnitId::QuartImp, UnitSpec{UnitName::QuartImp, QT_TRANSLATE_NOOP("Editor", "quart (Imperial)"), UnitSymbol::QuartImp, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::quart_imp}},
        {UnitId::QuartUs, UnitSpec{UnitName::QuartUs, QT_TRANSLATE_NOOP("Editor", "quart (US)"), UnitSymbol::QuartUs, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::quart_us}},
        {UnitId::BarrelOil, UnitSpec{UnitName::BarrelOil, QT_TRANSLATE_NOOP("Editor", "oil barrel"), UnitSymbol::BarrelOil, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::barrel_oil}},
        {UnitId::BarrelBeerUs, UnitSpec{UnitName::BarrelBeerUs, QT_TRANSLATE_NOOP("Editor", "beer barrel (US)"), UnitSymbol::BarrelBeerUs, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::barrel_beer_us}},
        {UnitId::Rod, UnitSpec{UnitName::Rod, "rod", UnitSymbol::Rod, {}, UnitFamily::Other, {UnitQuantity::Length}, NoPrefixes, &Units::rod}},
        {UnitId::SquareYard, UnitSpec{UnitName::SquareYard, QT_TRANSLATE_NOOP("Editor", "square yard"), UnitSymbol::SquareYard, {}, UnitFamily::Other, {UnitQuantity::Area}, NoPrefixes, &Units::square_yard}},
        {UnitId::CubicYard, UnitSpec{UnitName::CubicYard, QT_TRANSLATE_NOOP("Editor", "cubic yard"), UnitSymbol::CubicYard, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::cubic_yard}},
        {UnitId::ShortTon, UnitSpec{UnitName::ShortTon, QT_TRANSLATE_NOOP("Editor", "short ton"), UnitSymbol::ShortTon, {}, UnitFamily::Other, {UnitQuantity::Mass}, NoPrefixes, &Units::short_ton}},
        {UnitId::Stone, UnitSpec{UnitName::Stone, "stone", UnitSymbol::Stone, {}, UnitFamily::Other, {UnitQuantity::Mass}, NoPrefixes, &Units::stone}},
        {UnitId::Tablespoon, UnitSpec{UnitName::Tablespoon, QT_TRANSLATE_NOOP("Editor", "tablespoon"), UnitSymbol::Tablespoon, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::tablespoon}},
        {UnitId::TablespoonAu, UnitSpec{UnitName::TablespoonAu, QT_TRANSLATE_NOOP("Editor", "tablespoon (Australian)"), UnitSymbol::TablespoonAu, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::tablespoon_au}},
        {UnitId::TablespoonImp, UnitSpec{UnitName::TablespoonImp, QT_TRANSLATE_NOOP("Editor", "tablespoon (Imperial)"), UnitSymbol::TablespoonImp, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::tablespoon_imp}},
        {UnitId::TablespoonUs, UnitSpec{UnitName::TablespoonUs, QT_TRANSLATE_NOOP("Editor", "tablespoon (US)"), UnitSymbol::TablespoonUs, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::tablespoon_us}},
        {UnitId::DessertSpoon, UnitSpec{UnitName::DessertSpoon, QT_TRANSLATE_NOOP("Editor", "dessert spoon"), UnitSymbol::DessertSpoon, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::dessert_spoon}},
        {UnitId::Teaspoon, UnitSpec{UnitName::Teaspoon, QT_TRANSLATE_NOOP("Editor", "teaspoon"), UnitSymbol::Teaspoon, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::teaspoon}},
        {UnitId::TeaspoonImp, UnitSpec{UnitName::TeaspoonImp, QT_TRANSLATE_NOOP("Editor", "teaspoon (Imperial)"), UnitSymbol::TeaspoonImp, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::teaspoon_imp}},
        {UnitId::TeaspoonUs, UnitSpec{UnitName::TeaspoonUs, QT_TRANSLATE_NOOP("Editor", "teaspoon (US)"), UnitSymbol::TeaspoonUs, {}, UnitFamily::Other, {UnitQuantity::Volume}, NoPrefixes, &Units::teaspoon_us}},
        {UnitId::Torr, UnitSpec{UnitName::Torr, "Torr", UnitSymbol::Torr, {}, UnitFamily::Other, {UnitQuantity::Pressure}, NoPrefixes, &Units::torr}},
        {UnitId::Turn, UnitSpec{UnitName::Turn, QT_TRANSLATE_NOOP("Editor", "turn"), UnitSymbol::Turn, {UnitAltSymbol::Turn}, UnitFamily::Other, {UnitQuantity::PlaneAngle}, NoPrefixes, &Units::turn}},
        {UnitId::Revolution, UnitSpec{UnitName::Revolution, QT_TRANSLATE_NOOP("Editor", "revolution"), UnitSymbol::Revolution, {}, UnitFamily::Other, {UnitQuantity::PlaneAngle}, NoPrefixes, &Units::revolution}},
        {UnitId::RevolutionPerMinute, UnitSpec{UnitName::RevolutionPerMinute, QT_TRANSLATE_NOOP("Editor", "revolution per minute"), UnitSymbol::RevolutionPerMinute, {}, UnitFamily::Other, {UnitQuantity::Frequency}, NoPrefixes, &Units::revolution_per_minute}},
        {UnitId::Week, UnitSpec{UnitName::Week, QT_TRANSLATE_NOOP("Editor", "week"), UnitSymbol::Week, {}, UnitFamily::Other, {UnitQuantity::Time}, NoPrefixes, &Units::week}},
        {UnitId::KilowattHour, UnitSpec{UnitName::KilowattHour, QT_TRANSLATE_NOOP("Editor", "kilowatt hour"), UnitSymbol::KilowattHour, {}, UnitFamily::Other, {UnitQuantity::Energy, UnitQuantity::Work, UnitQuantity::AmountOfHeat}, NoPrefixes, &Units::kilowatt_hour}},
        {UnitId::MillimetreOfMercury, UnitSpec{UnitName::MillimetreOfMercury, QT_TRANSLATE_NOOP("Editor", "millimetre of mercury"), UnitSymbol::MillimetreOfMercury, {}, UnitFamily::Other, {UnitQuantity::Pressure}, NoPrefixes, &Units::millimetre_of_mercury}},
        {UnitId::Quad, UnitSpec{UnitName::Quad, "quad", UnitSymbol::Quad, {}, UnitFamily::Other, {UnitQuantity::AmountOfHeat}, NoPrefixes, &Units::quad}},
        {UnitId::Yard, UnitSpec{UnitName::Yard, QT_TRANSLATE_NOOP("Editor", "yard"), UnitSymbol::Yard, {}, UnitFamily::Other, {UnitQuantity::Length}, NoPrefixes, &Units::yard}},
        {UnitId::CenturyJulian, UnitSpec{UnitName::CenturyJulian, QT_TRANSLATE_NOOP("Editor", "Julian century"), UnitSymbol::CenturyJulian, {}, UnitFamily::Other, {UnitQuantity::Time}, NoPrefixes, &Units::julian_century}},
        {UnitId::YearJulian, UnitSpec{UnitName::YearJulian, QT_TRANSLATE_NOOP("Editor", "Julian year"), UnitSymbol::YearJulian, {}, UnitFamily::Other, {UnitQuantity::Time}, NoPrefixes, &Units::julian_year}},
        {UnitId::YearSidereal, UnitSpec{UnitName::YearSidereal, QT_TRANSLATE_NOOP("Editor", "sidereal year"), UnitSymbol::YearSidereal, {}, UnitFamily::Other, {UnitQuantity::Time}, NoPrefixes, &Units::sidereal_year}},
        {UnitId::YearTropical, UnitSpec{UnitName::YearTropical, QT_TRANSLATE_NOOP("Editor", "tropical year"), UnitSymbol::YearTropical, {}, UnitFamily::Other, {UnitQuantity::Time}, NoPrefixes, &Units::tropical_year}},
        // CGS units (Source #6). Magnetic units use the usual SI values.
        {UnitId::Dyne, UnitSpec{UnitName::Dyne, QT_TRANSLATE_NOOP("Editor", "dyne"), UnitSymbol::Dyne, {}, UnitFamily::Cgs, {UnitQuantity::Force}, NoPrefixes, &Units::dyne}},
        {UnitId::Erg, UnitSpec{UnitName::Erg, QT_TRANSLATE_NOOP("Editor", "erg"), UnitSymbol::Erg, {}, UnitFamily::Cgs, {UnitQuantity::Energy, UnitQuantity::Work}, NoPrefixes, &Units::erg}},
        {UnitId::Barye, UnitSpec{UnitName::Barye, QT_TRANSLATE_NOOP("Editor", "barye"), UnitSymbol::Barye, {}, UnitFamily::Cgs, {UnitQuantity::Pressure, UnitQuantity::Stress}, NoPrefixes, &Units::barye}},
        {UnitId::Poise, UnitSpec{UnitName::Poise, QT_TRANSLATE_NOOP("Editor", "poise"), UnitSymbol::Poise, {}, UnitFamily::Cgs, {UnitQuantity::DynamicViscosity}, SmallNegativeSiPrefixes, &Units::poise}},
        {UnitId::Stokes, UnitSpec{UnitName::Stokes, QT_TRANSLATE_NOOP("Editor", "stokes"), UnitSymbol::Stokes, {}, UnitFamily::Cgs, {UnitQuantity::KinematicViscosity}, SmallNegativeSiPrefixes, &Units::stokes, {}, true}},
        {UnitId::Galileo, UnitSpec{UnitName::Galileo, QT_TRANSLATE_NOOP("Editor", "gal"), UnitSymbol::Galileo, {}, UnitFamily::Cgs, {UnitQuantity::Acceleration}, NegativeEngineeringSiPrefixes, &Units::galileo}},
        {UnitId::Gauss, UnitSpec{UnitName::Gauss, QT_TRANSLATE_NOOP("Editor", "gauss"), UnitSymbol::Gauss, {}, UnitFamily::Cgs, {UnitQuantity::MagneticFluxDensity}, EngineeringSiPrefixes, &Units::gauss, {}, true}},
        {UnitId::Maxwell, UnitSpec{UnitName::Maxwell, QT_TRANSLATE_NOOP("Editor", "maxwell"), UnitSymbol::Maxwell, {}, UnitFamily::Cgs, {UnitQuantity::MagneticFlux}, NoPrefixes, &Units::maxwell}},
        {UnitId::Oersted, UnitSpec{UnitName::Oersted, QT_TRANSLATE_NOOP("Editor", "oersted"), UnitSymbol::Oersted, {}, UnitFamily::Cgs, {UnitQuantity::MagneticFieldStrength}, PositiveEngineeringSiPrefixes, &Units::oersted}},
        {UnitId::Kilocalorie, UnitSpec{UnitName::Kilocalorie, QT_TRANSLATE_NOOP("Editor", "kilocalorie"), UnitSymbol::Kilocalorie, {}, UnitFamily::Other, {UnitQuantity::AmountOfHeat}, NoPrefixes, &Units::kilocalorie}},
        {UnitId::MilePerGallonUs, UnitSpec{UnitName::MilePerGallonUs, QT_TRANSLATE_NOOP("Editor", "mile per US gallon"), UnitSymbol::MilePerGallonUs, {}, UnitFamily::Other, {UnitQuantity::FuelEconomy}, NoPrefixes, &Units::mile_per_gallon_us}},
        {UnitId::MilePerGallonImp, UnitSpec{UnitName::MilePerGallonImp, QT_TRANSLATE_NOOP("Editor", "mile per Imperial gallon"), UnitSymbol::MilePerGallonImp, {}, UnitFamily::Other, {UnitQuantity::FuelEconomy}, NoPrefixes, &Units::mile_per_gallon_imp}},
        {UnitId::LitrePer100Km, UnitSpec{UnitName::LitrePer100Km, QT_TRANSLATE_NOOP("Editor", "liter per 100 kilometers"), UnitSymbol::LitrePer100Km, {}, UnitFamily::Other, {UnitQuantity::FuelConsumption}, NoPrefixes, &Units::litre_per_100km}},
        // Watt hours and ampere hours: kWh keeps its own unit, so its name,
        // aliases and saved sessions stay the same. Volt-amperes and vars
        // have the dimension and scale of watts but are other quantities:
        // they are never chosen for a result unless they were used.
        {UnitId::WattHour, UnitSpec{UnitName::WattHour, QT_TRANSLATE_NOOP("Editor", "watt hour"), UnitSymbol::WattHour, {}, UnitFamily::Other, {UnitQuantity::Energy, UnitQuantity::Work, UnitQuantity::AmountOfHeat}, AllDecimalSiPrefixes, &Units::watt_hour}},
        {UnitId::AmpereHour, UnitSpec{UnitName::AmpereHour, QT_TRANSLATE_NOOP("Editor", "ampere hour"), UnitSymbol::AmpereHour, {}, UnitFamily::Other, {UnitQuantity::ElectricCharge}, AllDecimalSiPrefixes, &Units::ampere_hour}},
        {UnitId::VoltAmpere, UnitSpec{UnitName::VoltAmpere, QT_TRANSLATE_NOOP("Editor", "volt-ampere"), UnitSymbol::VoltAmpere, {}, UnitFamily::Other, {UnitQuantity::Power}, AllDecimalSiPrefixes, &Units::volt_ampere}},
        {UnitId::VoltAmpereReactive, UnitSpec{UnitName::VoltAmpereReactive, QT_TRANSLATE_NOOP("Editor", "volt-ampere reactive"), UnitSymbol::VoltAmpereReactive, {}, UnitFamily::Other, {UnitQuantity::Power}, AllDecimalSiPrefixes, &Units::volt_ampere_reactive}},
    };
    return specs;
}

// Stable textual keys for base dimensions used in expression rendering/parsing.
// Canonical base-unit names are derived from unit specs (see helpers below).
struct DimensionKeyEntry {
    UnitQuantity quantity;
    QString dimensionKey;
};

const std::array<DimensionKeyEntry, 8>& s_dimensionKeyEntries()
{
    // Keep these keys stable: they are consumed by
    // unitQuantityDimensionKey()/unitQuantityFromDimensionKey().
    static const std::array<DimensionKeyEntry, 8> entries = {{
        {UnitQuantity::Mass, QStringLiteral("mass")},
        {UnitQuantity::Length, QStringLiteral("length")},
        {UnitQuantity::Time, QStringLiteral("time")},
        {UnitQuantity::ElectricCurrent, QStringLiteral("electric current")},
        {UnitQuantity::ThermodynamicTemperature, QStringLiteral("temperature")},
        {UnitQuantity::AmountOfSubstance, QStringLiteral("amount")},
        {UnitQuantity::LuminousIntensity, QStringLiteral("luminous intensity")},
        {UnitQuantity::Information, QStringLiteral("information")}
    }};
    return entries;
}

#define SI_PREFIX_TABLE(X) \
    X(Quecto, quecto, "quecto", "q", -30) \
    X(Ronto, ronto, "ronto", "r", -27) \
    X(Yocto, yocto, "yocto", "y", -24) \
    X(Zepto, zepto, "zepto", "z", -21) \
    X(Atto, atto, "atto", "a", -18) \
    X(Femto, femto, "femto", "f", -15) \
    X(Pico, pico, "pico", "p", -12) \
    X(Nano, nano, "nano", "n", -9) \
    X(Micro, micro, "micro", QString(UnicodeChars::MicroSign), -6) \
    X(Milli, milli, "milli", "m", -3) \
    X(Centi, centi, "centi", "c", -2) \
    X(Deci, deci, "deci", "d", -1) \
    X(Deca, deca, "deca", "da", 1) \
    X(Hecto, hecto, "hecto", "h", 2) \
    X(Kilo, kilo, "kilo", "k", 3) \
    X(Mega, mega, "mega", "M", 6) \
    X(Giga, giga, "giga", "G", 9) \
    X(Tera, tera, "tera", "T", 12) \
    X(Peta, peta, "peta", "P", 15) \
    X(Exa, exa, "exa", "E", 18) \
    X(Zetta, zetta, "zetta", "Z", 21) \
    X(Yotta, yotta, "yotta", "Y", 24) \
    X(Ronna, ronna, "ronna", "R", 27) \
    X(Quetta, quetta, "quetta", "Q", 30)

#define BINARY_PREFIX_TABLE(X) \
    X(Kibi, kibi, "kibi", "Ki", 10) \
    X(Mebi, mebi, "mebi", "Mi", 20) \
    X(Gibi, gibi, "gibi", "Gi", 30) \
    X(Tebi, tebi, "tebi", "Ti", 40) \
    X(Pebi, pebi, "pebi", "Pi", 50) \
    X(Exbi, exbi, "exbi", "Ei", 60) \
    X(Zebi, zebi, "zebi", "Zi", 70) \
    X(Yobi, yobi, "yobi", "Yi", 80) \
    X(Robi, robi, "robi", "Ri", 90) \
    X(Quebi, quebi, "quebi", "Qi", 100)

struct UnitDefinition {
    UnitId id;
    // Prefix lists have static storage and never change after initialization.
    const PrefixSpec* prefix = nullptr;
    QString nameAliasTarget = {};
    bool pluralAlias = false;
};

struct UnitRegistry {
    QHash<QString, UnitDefinition> definitionsByIdentifier;
    QHash<QString, QStringList> nameAliasesByIdentifier;
    QHash<QString, QString> localizedByIdentifier;
    QSet<QString> prefixedIdentifiers;
    QSet<QString> angleIdentifiers;
    QHash<QString, AffineDefinition> affineByIdentifier;
};

// Returns the stable textual key for a base dimension quantity.
// Used by formatting/parsing fallback paths for unnamed dimensions.
QString unitQuantityDimensionKey(UnitQuantity quantity)
{
    for (const DimensionKeyEntry& entry : s_dimensionKeyEntries()) {
        if (entry.quantity == quantity)
            return entry.dimensionKey;
    }
    return QString();
}

// Parses a textual base-dimension key back into UnitQuantity.
// Returns false for unknown keys or null output pointers.
bool unitQuantityFromDimensionKey(const QString& key, UnitQuantity* out)
{
    if (!out)
        return false;

    for (const DimensionKeyEntry& entry : s_dimensionKeyEntries()) {
        if (key == entry.dimensionKey) {
            *out = entry.quantity;
            return true;
        }
    }
    return false;
}

// Normalizes user-provided unit text for identifier lookups:
// trims, removes outer parentheses, and lowercases.
QString normalizeUnitName(const QString& name)
{
    QString normalized = name.trimmed();
    if (normalized.startsWith(MathDsl::GroupStart)
        && normalized.endsWith(MathDsl::GroupEnd)
        && normalized.size() > 2)
        normalized = normalized.mid(1, normalized.size() - 2).trimmed();
    return normalized.toLower();
}

// Marks units that should be preferred as canonical display names
// when rendering matched dimensions.
bool isPreferredCanonicalDisplayUnit(UnitId id)
{
    switch (id) {
    case UnitId::Newton: case UnitId::Joule: case UnitId::Watt: case UnitId::Pascal:
    case UnitId::Coulomb: case UnitId::Volt: case UnitId::Ohm: case UnitId::Siemens:
    case UnitId::Farad: case UnitId::Weber: case UnitId::Tesla: case UnitId::Henry:
    case UnitId::Hertz: case UnitId::Becquerel: case UnitId::Gray: case UnitId::Sievert:
    case UnitId::Katal: case UnitId::Lumen: case UnitId::Lux:
        return true;
    default:
        return false;
    }
}

// Returns predefined phrase fragments used when composing display text.
QStringView unitPhrase(UnitPhraseId key)
{
    switch (key) {
    case UnitPhraseId::NewtonMetre: return UnitText::NewtonMetre;
    case UnitPhraseId::WattSecond: return UnitText::WattSecond;
    case UnitPhraseId::VoltSquaredAmpere: return UnitText::VoltSquaredAmpere;
    case UnitPhraseId::JoulePerSquareMetre: return UnitText::JoulePerSquareMetre;
    case UnitPhraseId::JoulePerCubicMetre: return UnitText::JoulePerCubicMetre;
    default: return QStringView();
    }
}

HNumber s_celsiusToKelvin(const HNumber& c)
{
    return c + HNumber("273.15");
}

HNumber s_kelvinToCelsius(const HNumber& k)
{
    return k - HNumber("273.15");
}

HNumber s_fahrenheitToKelvin(const HNumber& f)
{
    return (f + HNumber("459.67")) * HNumber("5") / HNumber("9");
}

HNumber s_kelvinToFahrenheit(const HNumber& k)
{
    return k * HNumber("9") / HNumber("5") - HNumber("459.67");
}

Quantity s_powerOfTen(int exponent)
{
    HNumber result(1);
    const HNumber ten(10);
    if (exponent >= 0) {
        for (int i = 0; i < exponent; ++i)
            result *= ten;
    } else {
        for (int i = 0; i < -exponent; ++i)
            result /= ten;
    }
    return Quantity(result);
}

Quantity s_powerOfTwo(int exponent)
{
    HNumber result(1);
    const HNumber two(2);
    for (int i = 0; i < exponent; ++i)
        result *= two;
    return Quantity(result);
}

const Quantity s_hartreeEnergyUnit()
{
    Quantity hartreeEnergy = HNumber("4.3597447222060e-18") * Units::joule();
    hartreeEnergy.setDisplayUnit(Units::joule().numericValue(), unitName(UnitId::Joule));
    return hartreeEnergy;
}

const QList<UnitId>& s_unitSpecOrder()
{
    static const QList<UnitId> order = [] {
        QList<UnitId> ids = s_unitSpecs().keys();
        std::sort(ids.begin(), ids.end(), [](UnitId a, UnitId b) {
            return static_cast<int>(a) < static_cast<int>(b);
        });
        return ids;
    }();
    return order;
}

QString s_baseUnitCanonicalNameForQuantity(UnitQuantity quantity)
{
    // Single source of truth:
    // infer canonical base-unit names from SI base rows in unit specs.
    const QHash<UnitId, UnitSpec>& specs = s_unitSpecs();
    for (const UnitId id : s_unitSpecOrder()) {
        const UnitSpec& spec = specs.value(id);
        if (spec.family != UnitFamily::SiBase || spec.quantities.isEmpty())
            continue;
        if (spec.quantities.first() == quantity)
            return spec.name;
    }
    return QString();
}

const QList<UnitQuantity>& s_baseDimensionOutputOrder()
{
    // Preferred base-dimension print order for fallback decomposition.
    static const QList<UnitQuantity> order = {
        UnitQuantity::Mass,
        UnitQuantity::Length,
        UnitQuantity::Time,
        UnitQuantity::ElectricCurrent,
        UnitQuantity::ThermodynamicTemperature,
        UnitQuantity::AmountOfSubstance,
        UnitQuantity::LuminousIntensity,
        UnitQuantity::Information
    };
    return order;
}

int s_baseDimensionOutputOrderIndex(UnitQuantity quantity)
{
    // Order index space starts at 2 because compact sorting reserves:
    // 0 => coulomb, 1 => joule.
    const int index = s_baseDimensionOutputOrder().indexOf(quantity);
    return index < 0 ? 100 : (2 + index);
}

struct ReadableUnitScore {
    int bucket = 3;
    HNumber value = HNumber(0);
};

ReadableUnitScore readableUnitScore(const HNumber& baseValue, const CNumber& unit)
{
    const auto abs = [](const HNumber& value) {
        return value < HNumber(0) ? -value : value;
    };

    ReadableUnitScore score;
    if (!unit.isNearReal() || unit.real.isNearZero())
        return score;

    score.value = abs(baseValue / unit.real);
    if (score.value >= HNumber(1) && score.value < HNumber(1000)) {
        score.bucket = 0;
    } else if (score.value >= HNumber(1000)) {
        score.bucket = 1;
    } else {
        score.bucket = 2;
    }
    return score;
}

bool isBetterReadableUnitScore(const ReadableUnitScore& a, const ReadableUnitScore& b)
{
    if (a.bucket != b.bucket)
        return a.bucket < b.bucket;
    if (a.bucket == 0)
        return a.value < b.value;
    if (a.bucket == 1)
        return a.value < b.value;
    if (a.bucket == 2)
        return a.value > b.value;
    return false;
}

const QList<PrefixSpec>& s_siPrefixes()
{
    static const QList<PrefixSpec> prefixes = {
#define SI_PREFIX_SPEC(id, func, name, symbol, exponent) \
        {PrefixId::id, name, symbol, exponent, s_powerOfTen(exponent)},
        SI_PREFIX_TABLE(SI_PREFIX_SPEC)
#undef SI_PREFIX_SPEC
    };
    return prefixes;
}

const QList<PrefixSpec>& s_binaryPrefixes()
{
    static const QList<PrefixSpec> prefixes = {
#define BINARY_PREFIX_SPEC(id, func, name, symbol, exponent) \
        {PrefixId::id, name, symbol, exponent, s_powerOfTwo(exponent)},
        BINARY_PREFIX_TABLE(BINARY_PREFIX_SPEC)
#undef BINARY_PREFIX_SPEC
    };
    return prefixes;
}

const QList<UnitPrefixSpec>& siPrefixes()
{
    return s_siPrefixes();
}

const QList<UnitPrefixSpec>& binaryIecPrefixes()
{
    return s_binaryPrefixes();
}

int unitPrefixPolicy(UnitId id)
{
    const auto it = s_unitSpecs().constFind(id);
    if (it == s_unitSpecs().constEnd())
        return NoPrefixes;
    return it.value().prefixPolicy;
}

bool unitPrefixPolicyAllows(int policy, const UnitPrefixSpec& prefix, bool binaryPrefix)
{
    if (binaryPrefix)
        return policy & BinaryIecPrefixes;

    if (prefix.power == 0)
        return false;

    const bool engineering = prefix.power % 3 == 0;
    if (prefix.power < 0)
        return policy & (engineering ? NegativeEngineeringSiPrefixes : SmallNegativeSiPrefixes);
    return policy & (engineering ? PositiveEngineeringSiPrefixes : SmallPositiveSiPrefixes);
}

QString unitSiPrefixBaseSymbol(UnitId id)
{
    const UnitId baseId = id == UnitId::Kilogram ? UnitId::Gram : id;
    const auto it = s_unitSpecs().constFind(baseId);
    if (it == s_unitSpecs().constEnd() || it.value().prefixPolicy == NoPrefixes)
        return QString();
    return it.value().symbol;
}

CNumber unitSiPrefixBaseValue(UnitId id)
{
    const UnitId baseId = id == UnitId::Kilogram ? UnitId::Gram : id;
    const auto it = s_unitSpecs().constFind(baseId);
    if (it == s_unitSpecs().constEnd() || !it.value().linearValue)
        return CNumber(0);
    return it.value().linearValue().numericValue();
}

bool shouldAddSiPrefixedShortAlias(const QString& prefixSymbol, const QString& unitShortName)
{
    Q_UNUSED(prefixSymbol)
    Q_UNUSED(unitShortName)
    return true;
}

enum class AngleUnitKind {
    None,
    Radian,
    Degree,
    Gradian,
    Turn,
    Arcminute,
    Arcsecond,
    Milliarcsecond,
    Microarcsecond
};

// Normalizes explicit angle unit tokens, including masculine ordinal aliasing.
QString normalizeAngleUnitName(const QString& unitName)
{
    QString normalized = unitName.trimmed().toLower();
    normalized.replace(UnicodeChars::MasculineOrdinalIndicator, UnicodeChars::DegreeSign); // º -> °
    return normalized;
}

AngleUnitKind angleUnitKindFromName(const QString& name)
{
    const QString normalized = normalizeAngleUnitName(name);
    if (normalized == unitName(UnitId::Radian)
        || normalized == UnitSymbol::Radian)
        return AngleUnitKind::Radian;
    if (normalized == unitName(UnitId::Degree)
        || normalized == UnitAltSymbol::Degree1
        || normalized == UnitSymbol::Degree)
        return AngleUnitKind::Degree;
    if (normalized == UnitName::Gradian
        || normalized == UnitSymbol::Gradian)
        return AngleUnitKind::Gradian;
    if (normalized == UnitName::Turn
        || normalized == UnitSymbol::Turn
        || normalized == UnitName::Revolution
        || normalized == UnitSymbol::Revolution)
        return AngleUnitKind::Turn;
    if (normalized == unitName(UnitId::Arcminute)
        || normalized == UnitAltSymbol::Arcminute
        || normalized == UnitSymbol::Arcminute)
        return AngleUnitKind::Arcminute;
    if (normalized == unitName(UnitId::Arcsecond)
        || normalized == UnitAltSymbol::Arcsecond
        || normalized == UnitSymbol::Arcsecond)
        return AngleUnitKind::Arcsecond;
    if (normalized == unitName(UnitId::Milliarcsecond)
        || normalized == UnitSymbol::Milliarcsecond)
        return AngleUnitKind::Milliarcsecond;
    if (normalized == unitName(UnitId::Microarcsecond)
        || normalized == UnitSymbol::Microarcsecond
        || normalized == UnitAltSymbol::MicroarcsecondAscii)
        return AngleUnitKind::Microarcsecond;
    return AngleUnitKind::None;
}

// Parts of a full turn in a non-radian angle unit, or nullptr for radians.
static const char* angleUnitsPerTurn(AngleUnitKind angleUnit)
{
    switch (angleUnit) {
    case AngleUnitKind::Degree: return "360";
    case AngleUnitKind::Gradian: return "400";
    case AngleUnitKind::Turn: return "1";
    case AngleUnitKind::Arcminute: return "21600";
    case AngleUnitKind::Arcsecond: return "1296000";
    case AngleUnitKind::Milliarcsecond: return "1296000000";
    case AngleUnitKind::Microarcsecond: return "1296000000000";
    default: return nullptr;
    }
}

// The angle unit of an angle mode.
static AngleUnitKind angleModeUnitKind(char angleMode)
{
    switch (angleMode) {
    case 'd': return AngleUnitKind::Degree;
    case 'g': return AngleUnitKind::Gradian;
    case 't': case 'v': return AngleUnitKind::Turn;
    default: return AngleUnitKind::Radian;
    }
}

Quantity untypedAngleUnitValueForMode(AngleUnitKind angleUnit, char angleMode);

// Angle values depend on the angle mode, so they never take part in a typed
// unit.
Quantity angleUnitValueForMode(AngleUnitKind angleUnit, char angleMode)
{
    Quantity value = untypedAngleUnitValueForMode(angleUnit, angleMode);
    value.setTypedUnitState(TypedUnitState::Unsupported);
    return value;
}

Quantity untypedAngleUnitValueForMode(AngleUnitKind angleUnit, char angleMode)
{
    // Between two non-radian units the ratio is rational, so compute it
    // without pi. Then 1[gon] is exactly 0.9 degrees, and 1e70[gon] in
    // degrees mode is a whole number of turns. A ratio with radians involves
    // pi and rounds, so a huge angle such as 1e76[deg] in radians mode keeps
    // only its relative precision and periodic functions of it lose digits.
    const char* unitParts = angleUnitsPerTurn(angleUnit);
    const char* modeParts = angleUnitsPerTurn(angleModeUnitKind(angleMode));
    if (unitParts && modeParts) {
        Quantity value(HMath::fromIntegerRatio(modeParts, unitParts));
        value.setDisplayUnit(Quantity(1).numericValue(), Units::angleModeUnitSymbol(angleMode));
        return value;
    }

    Quantity modeReference = Units::radian();
    if (angleMode == 'd')
        modeReference = Units::degree();
    else if (angleMode == 'g')
        modeReference = Units::gradian();
    else if (angleMode == 't' || angleMode == 'v')
        modeReference = Units::turn();

    if (angleUnit == AngleUnitKind::Radian) {
        Quantity rad = Units::radian() / modeReference;
        rad.setDisplayUnit(Quantity(1).numericValue(), Units::angleModeUnitSymbol(angleMode));
        return rad;
    }

    if (angleUnit == AngleUnitKind::Degree) {
        Quantity degree = Units::degree() / modeReference;
        degree.setDisplayUnit(Quantity(1).numericValue(), Units::angleModeUnitSymbol(angleMode));
        return degree;
    }
    if (angleUnit == AngleUnitKind::Gradian) {
        Quantity gradian = Units::gradian() / modeReference;
        gradian.setDisplayUnit(Quantity(1).numericValue(), Units::angleModeUnitSymbol(angleMode));
        return gradian;
    }
    if (angleUnit == AngleUnitKind::Turn) {
        Quantity turn = Units::turn() / modeReference;
        turn.setDisplayUnit(Quantity(1).numericValue(), Units::angleModeUnitSymbol(angleMode));
        return turn;
    }
    if (angleUnit == AngleUnitKind::Arcminute) {
        Quantity arcminute = Units::arcminute() / modeReference;
        arcminute.setDisplayUnit(Quantity(1).numericValue(), Units::angleModeUnitSymbol(angleMode));
        return arcminute;
    }
    if (angleUnit == AngleUnitKind::Arcsecond) {
        Quantity arcsecond = Units::arcsecond() / modeReference;
        arcsecond.setDisplayUnit(Quantity(1).numericValue(), Units::angleModeUnitSymbol(angleMode));
        return arcsecond;
    }
    if (angleUnit == AngleUnitKind::Milliarcsecond) {
        Quantity milliarcsecond = Units::milliarcsecond() / modeReference;
        milliarcsecond.setDisplayUnit(Quantity(1).numericValue(), Units::angleModeUnitSymbol(angleMode));
        return milliarcsecond;
    }
    if (angleUnit == AngleUnitKind::Microarcsecond) {
        Quantity microarcsecond = Units::microarcsecond() / modeReference;
        microarcsecond.setDisplayUnit(Quantity(1).numericValue(), Units::angleModeUnitSymbol(angleMode));
        return microarcsecond;
    }
    return Quantity(0);
}

bool tryGetPrefixedExplicitAngleUnitValueForMode(const QString& identifier,
                                                 char angleMode,
                                                 Quantity* out)
{
    if (!out)
        return false;

    const QString normalized = UnicodeChars::normalizeUnitSymbolAliases(identifier.trimmed());
    if (normalized.isEmpty())
        return false;

    const auto tryMatchPrefix = [&](const QString& prefixText,
                                    const Quantity& prefixValue,
                                    Qt::CaseSensitivity caseSensitivity) {
        if (!normalized.startsWith(prefixText, caseSensitivity))
            return false;
        const QString base = normalized.mid(prefixText.size());
        const AngleUnitKind baseUnitKind = angleUnitKindFromName(base);
        if (baseUnitKind == AngleUnitKind::None)
            return false;
        *out = prefixValue * angleUnitValueForMode(baseUnitKind, angleMode);
        return true;
    };

    for (const PrefixSpec& prefix : s_siPrefixes()) {
        if (tryMatchPrefix(prefix.longName, prefix.value, Qt::CaseInsensitive))
            return true;
        if (tryMatchPrefix(prefix.symbol, prefix.value, Qt::CaseSensitive))
            return true;
        if (prefix.id == PrefixId::Micro
            && tryMatchPrefix(QStringLiteral("u"), prefix.value, Qt::CaseSensitive))
        {
            return true;
        }
    }

    return false;
}

QString unitName(UnitId id)
{
    const auto it = s_unitSpecs().constFind(id);
    return it == s_unitSpecs().constEnd() ? QString() : it.value().name;
}

const char* unitLocalizedName(UnitId id)
{
    const auto it = s_unitSpecs().constFind(id);
    if (it == s_unitSpecs().constEnd())
        return "";
    return it.value().localized ? it.value().localized : "";
}

QString unitLocalizedIdentifierName(const QString& identifier)
{
    const auto it = s_unitRegistry().localizedByIdentifier.constFind(Units::resolveUnitNameAlias(identifier));
    if (it != s_unitRegistry().localizedByIdentifier.constEnd())
        return it.value();

    const UnitId id = unitIdForName(identifier);
    return id == UnitId::Unknown ? QString() : QString::fromUtf8(unitLocalizedName(id));
}

bool isUnitLocalizedNameTranslatable(const QString& localizedName)
{
    static const QSet<QString> untranslatableNames = {
        QStringLiteral("acre"),
        QStringLiteral("Ampere"),
        QStringLiteral("Becquerel"),
        QStringLiteral("bit"),
        QStringLiteral("candela"),
        QStringLiteral("Coulomb"),
        QStringLiteral("Farad"),
        QStringLiteral("Gray"),
        QStringLiteral("Henry"),
        QStringLiteral("Hertz"),
        QStringLiteral("Joule"),
        QStringLiteral("katal"),
        QStringLiteral("Kelvin"),
        QStringLiteral("lumen"),
        QStringLiteral("lux"),
        QStringLiteral("nat"),
        QStringLiteral("Newton"),
        QStringLiteral("Ohm"),
        QStringLiteral("Pascal"),
        QStringLiteral("quad"),
        QStringLiteral("Siemens"),
        QStringLiteral("sievert"),
        QStringLiteral("stone"),
        QStringLiteral("Tesla"),
        QStringLiteral("Torr"),
        QStringLiteral("Volt"),
        QStringLiteral("Watt"),
        QStringLiteral("Weber"),
    };

    return !untranslatableNames.contains(localizedName);
}

QString unitSymbol(UnitId id)
{
    return s_unitSpecs().value(id).symbol;
}

const QList<UnitId>& builtInUnitIds()
{
    return s_unitSpecOrder();
}

QStringList unitAliases(UnitId id)
{
    const auto it = s_unitSpecs().constFind(id);
    if (it == s_unitSpecs().constEnd())
        return {};
    return it.value().aliases + s_unitRegistry().nameAliasesByIdentifier.value(it.value().name);
}

QList<UnitQuantity> unitQuantities(UnitId id)
{
    const auto it = s_unitSpecs().constFind(id);
    return it == s_unitSpecs().constEnd() ? QList<UnitQuantity>() : it.value().quantities;
}

bool isCoherentSiUnit(UnitId id)
{
    const auto it = s_unitSpecs().constFind(id);
    if (it == s_unitSpecs().constEnd())
        return false;
    return id == UnitId::Gram
        || it.value().family == UnitFamily::SiBase
        || it.value().family == UnitFamily::SiDerived;
}

QList<PrefixedUnitVariant> prefixedUnitVariants(UnitId id)
{
    QList<PrefixedUnitVariant> variants;
    const auto specIt = s_unitSpecs().constFind(id);
    if (specIt == s_unitSpecs().constEnd() || specIt.value().prefixPolicy == NoPrefixes)
        return variants;
    const UnitSpec& spec = specIt.value();
    const UnitRegistry& registry = s_unitRegistry();

    // Use the identifiers that the registry made for this prefix. When two
    // units make the same identifier, the registry keeps the first one.
    const auto ownIdentifier = [&](const QString& identifier, const PrefixSpec& prefix) {
        const auto it = registry.definitionsByIdentifier.constFind(identifier);
        const bool own = it != registry.definitionsByIdentifier.constEnd()
            && it.value().id == id && it.value().prefix == &prefix;
        return own ? identifier : QString();
    };
    const auto addVariant = [&](const PrefixSpec& prefix, bool binaryPrefix) {
        if (!unitPrefixPolicyAllows(spec.prefixPolicy, prefix, binaryPrefix))
            return;
        if (!binaryPrefix && (id == UnitId::SquareMetre || id == UnitId::CubicMetre))
            return;
        PrefixedUnitVariant variant;
        variant.id = id;
        variant.name = ownIdentifier(prefix.longName + spec.name, prefix);
        if (variant.name.isEmpty())
            return;
        if (!spec.symbol.isEmpty())
            variant.symbol = ownIdentifier(prefix.symbol + spec.symbol, prefix);
        // Only SI prefixes use the first alias, as in the registry.
        if (!binaryPrefix && !spec.aliases.isEmpty() && !spec.aliases.first().isEmpty()) {
            const QString alias = ownIdentifier(prefix.symbol + spec.aliases.first(), prefix);
            if (!alias.isEmpty())
                variant.aliases.append(alias);
        }
        variant.aliases += registry.nameAliasesByIdentifier.value(variant.name);
        variant.localizedName = registry.localizedByIdentifier.value(variant.name);
        variants.append(variant);
    };

    for (const PrefixSpec& prefix : s_siPrefixes())
        addVariant(prefix, false);
    for (const PrefixSpec& prefix : s_binaryPrefixes())
        addVariant(prefix, true);
    return variants;
}

QString Units::angleModeUnitSymbol(char angleMode)
{
    if (angleMode == 'd')
        return UnitSymbol::Degree;
    if (angleMode == 'g')
        return UnitSymbol::Gradian;
    if (angleMode == 't')
        return UnitSymbol::Turn;
    if (angleMode == 'v')
        return UnitSymbol::Revolution;
    return UnitSymbol::Radian;
}

QString Units::degreeAliasSymbol()
{
    return UnitAltSymbol::Degree1;
}

QString Units::arcminuteAliasSymbol()
{
    return UnitAltSymbol::Arcminute;
}

QString Units::arcsecondAliasSymbol()
{
    return UnitAltSymbol::Arcsecond;
}

QStringList Units::affineUnitAliases(UnitId id)
{
    switch (id) {
    case UnitId::DegreeCelsius:
        return {
            UnitAltSymbol::DegreeCelsius1,
            UnitAltSymbol::DegreeCelsius2,
            UnitAltSymbol::DegreeCelsius3,
            UnitAltSymbol::DegreeCelsius4,
            UnitAltSymbol::DegreeCelsius5
        };
    case UnitId::DegreeFahrenheit:
        return {
            UnitAltSymbol::DegreeFahrenheit1,
            UnitAltSymbol::DegreeFahrenheit2,
            UnitAltSymbol::DegreeFahrenheit3,
            UnitAltSymbol::DegreeFahrenheit4,
            UnitAltSymbol::DegreeFahrenheit5
        };
    default:
        return {};
    }
}

QString prefixName(PrefixId id)
{
    for (const PrefixSpec& prefix : s_siPrefixes()) {
        if (prefix.id == id)
            return prefix.longName;
    }
    for (const PrefixSpec& prefix : s_binaryPrefixes()) {
        if (prefix.id == id)
            return prefix.longName;
    }
    return QString();
}

QString prefixSymbol(PrefixId id)
{
    for (const PrefixSpec& prefix : s_siPrefixes()) {
        if (prefix.id == id)
            return prefix.symbol;
    }
    for (const PrefixSpec& prefix : s_binaryPrefixes()) {
        if (prefix.id == id)
            return prefix.symbol;
    }
    return QString();
}

PrefixId prefixId(const QString& normalizedName)
{
    const QString key = normalizedName.trimmed();
    for (const PrefixSpec& prefix : s_siPrefixes()) {
        if (key == prefix.longName || key == prefix.symbol)
            return prefix.id;
    }
    for (const PrefixSpec& prefix : s_binaryPrefixes()) {
        if (key == prefix.longName || key == prefix.symbol)
            return prefix.id;
    }
    return PrefixId::Unknown;
}

const QList<PrefixId>& siPrefixIds()
{
    static const QList<PrefixId> ids = [] {
        QList<PrefixId> list;
        for (const PrefixSpec& prefix : s_siPrefixes())
            list.append(prefix.id);
        return list;
    }();
    return ids;
}

const QList<PrefixId>& binaryPrefixIds()
{
    static const QList<PrefixId> ids = [] {
        QList<PrefixId> list;
        for (const PrefixSpec& prefix : s_binaryPrefixes())
            list.append(prefix.id);
        return list;
    }();
    return ids;
}

Quantity unitValue(UnitId id)
{
    const auto it = s_unitSpecs().constFind(id);
    if (it == s_unitSpecs().constEnd())
        return Quantity(1);
    const UnitSpec& spec = it.value();
    return spec.linearValue ? spec.linearValue() : Quantity(1);
}

/*
   Resolve a normalized unit identifier (canonical name or supported alias)
   to its UnitId.

   Expected input:
   - already normalized text (for example via normalizeUnitName()).
   - case-insensitive handling is achieved by normalization before calling.

   Optimization:
   - Uses a function-local static QHash<QString, UnitId> built once on first
     call, then reused for all subsequent lookups.
   - Canonical names/symbols/aliases are inferred from unit specs
     (single source of truth).
 */
UnitId unitId(const QString& name)
{
    static const QHash<QString, UnitId> byName = [] {
        QHash<QString, UnitId> map;
        QHash<QString, int> normalizedSymbolUseCount;
        const QHash<UnitId, UnitSpec>& specs = s_unitSpecs();
        for (const UnitId id : s_unitSpecOrder()) {
            const UnitSpec& spec = specs.value(id);
            // Exact-case symbols are resolved by unitIdForName() only.
            if (!spec.symbol.isEmpty() && !spec.exactCaseSymbol) {
                const QString normalizedSymbol = normalizeUnitName(spec.symbol);
                normalizedSymbolUseCount.insert(
                    normalizedSymbol,
                    normalizedSymbolUseCount.value(normalizedSymbol, 0) + 1);
            }
        }

        const auto insertIfMissing = [&](const QString& key, UnitId id) {
            if (key.isEmpty() || map.contains(key))
                return;
            map.insert(key, id);
        };
        for (const UnitId id : s_unitSpecOrder()) {
            const UnitSpec& spec = specs.value(id);
            insertIfMissing(normalizeUnitName(spec.name), id);
            if (!spec.symbol.isEmpty() && !spec.exactCaseSymbol) {
                const QString normalizedSymbol = normalizeUnitName(spec.symbol);
                if (normalizedSymbolUseCount.value(normalizedSymbol) == 1)
                    insertIfMissing(normalizedSymbol, id);
            }
            for (const QString& alias : spec.aliases) {
                if (alias.isEmpty())
                    continue;
                insertIfMissing(normalizeUnitName(alias), id);
            }
        }
        return map;
    }();
    return byName.value(name, UnitId::Unknown);
}

UnitId unitIdForName(const QString& name)
{
    static const QHash<QString, UnitId> exactCaseSymbols = [] {
        QHash<QString, UnitId> map;
        const QHash<UnitId, UnitSpec>& specs = s_unitSpecs();
        for (const UnitId id : s_unitSpecOrder()) {
            const UnitSpec& spec = specs.value(id);
            if (spec.exactCaseSymbol && !spec.symbol.isEmpty())
                map.insert(spec.symbol, id);
        }
        return map;
    }();

    // Same trimming and parenthesis handling as normalizeUnitName(), but
    // without case folding.
    QString text = name.trimmed();
    if (text.startsWith(MathDsl::GroupStart)
        && text.endsWith(MathDsl::GroupEnd)
        && text.size() > 2)
        text = text.mid(1, text.size() - 2).trimmed();
    const auto it = exactCaseSymbols.constFind(text);
    if (it != exactCaseSymbols.constEnd())
        return it.value();

    // A prefixed identifier never names a base unit. Without this check,
    // case folding would read kG (kilogauss) as kg.
    const auto& definitions = s_unitRegistry().definitionsByIdentifier;
    const auto definition = definitions.constFind(text);
    if (definition != definitions.constEnd()) {
        if (definition->prefix)
            return UnitId::Unknown;
        if (!definition->nameAliasTarget.isEmpty())
            return definition->id;
    }

    return unitId(normalizeUnitName(name));
}

UnitId Units::fuelUnitId(const QString& name)
{
    const QString identifier = resolveUnitNameAlias(name);
    if (identifier == UnitName::MilePerGallonUs || identifier == UnitSymbol::MilePerGallonUs)
        return UnitId::MilePerGallonUs;
    if (identifier == UnitName::MilePerGallonImp || identifier == UnitSymbol::MilePerGallonImp)
        return UnitId::MilePerGallonImp;
    if (identifier == UnitName::LitrePer100Km || identifier == UnitSymbol::LitrePer100Km)
        return UnitId::LitrePer100Km;
    return UnitId::Unknown;
}

std::optional<UnitRatio> Units::fuelUnitRatio(UnitId id)
{
    switch (id) {
    case UnitId::MilePerGallonUs:
        return UnitRatio{mile(), gallon_us()};
    case UnitId::MilePerGallonImp:
        return UnitRatio{mile(), gallon_imp()};
    case UnitId::LitrePer100Km:
        return UnitRatio{litre(), HNumber(100) * kilo() * metre()};
    default:
        return std::nullopt;
    }
}

static Quantity s_fuelUnitValue(UnitId id)
{
    const auto ratio = Units::fuelUnitRatio(id);
    return ratio->numerator / ratio->denominator;
}

template <typename Builder>
const Quantity s_cachedUnit(QMap<QString, Quantity>& cache, const QString& name, Builder&& builder)
{
    auto it = cache.constFind(name);
    if (it == cache.cend()) {
        StartupDiagnostics::Scope timing("Construct built-in unit value");
        it = cache.insert(name, builder());
    }
    return it.value();
}

// Builds a base-unit quantity from the spec dimension list of a canonical name.
Quantity s_baseUnitFromDefinitions(const QString& canonicalName)
{
    const QHash<UnitId, UnitSpec>& specs = s_unitSpecs();
    for (const UnitId id : s_unitSpecOrder()) {
        const UnitSpec& spec = specs.constFind(id).value();
        if (spec.name != canonicalName)
            continue;
        if (spec.quantities.isEmpty())
            break;
        Quantity value(1);
        value.modifyDimension(spec.quantities.first(), 1);
        return value;
    }
    return Quantity(1);
}

template <typename FallbackBuilder>
Quantity s_unitValueFromDefinitions(const QString& canonicalName,
                                    const Quantity (*selfGetter)(),
                                    FallbackBuilder&& fallbackBuilder)
{
    // Uses declarative spec linear value when available; otherwise keeps
    // the fallback builder expression for compatibility.
    const QHash<UnitId, UnitSpec>& specs = s_unitSpecs();
    for (const UnitId id : s_unitSpecOrder()) {
        const UnitSpec& spec = specs.constFind(id).value();
        if (spec.name != canonicalName)
            continue;
        if (spec.linearValue && spec.linearValue != selfGetter)
            return spec.linearValue();
        break;
    }
    Quantity fallbackValue = fallbackBuilder();
    // Joule is defined from N*m. Without this explicit override, the fallback
    // display token propagates as "newton metre", which then leaks into heat
    // units derived from joule (for example Btu). Keep joule's canonical name
    // so conversions like Btu -> J and Btu -> joule render as energy units.
    if (canonicalName == UnitName::Joule)
        fallbackValue.setDisplayUnit(fallbackValue.numericValue(), canonicalName);
    return fallbackValue;
}

// A value for a unit definition with a name of its own, so that a unit such
// as VA never shows as W, and a prefixed form such as kVA keeps its name in
// later calculations, like kW.
Quantity s_namedUnit(Quantity value, const QString& name)
{
    value.setDisplayUnit(value.numericValue(), name);
    return value;
}

#define DEFINE_DERIVED_UNIT(name, value) \
    const Quantity Units::name() \
    { \
        const QString unitKey = QStringLiteral(#name); \
        return s_cachedUnit(m_cache, unitKey, [unitKey]() { \
            return s_unitValueFromDefinitions(unitKey, &Units::name, []() { \
                return Quantity(value); \
            }); \
        }); \
    }

#define DEFINE_BASE_UNIT(name) \
    const Quantity Units::name() \
    { \
        const QString unitKey = QStringLiteral(#name); \
        return s_cachedUnit(m_cache, unitKey, [unitKey]() { return s_baseUnitFromDefinitions(unitKey); }); \
    }

QHash<QMap<UnitQuantity, Rational>, Unit> Units::m_matchLookup;
QMap<QString, Quantity> Units::m_cache;


// Adds a normalized quantity->name mapping into the canonical match table.
void Units::pushUnit(Quantity q, QString name)
{
    q.cleanDimension();
    Unit u(name, q);
    m_matchLookup.insert(q.getDimensionByQuantity(), u);
}


// Initialize the lookup table for automatic matching.
void Units::initTable()
{
    StartupDiagnostics::Scope timing("Initialize unit lookup tables");
    // Base canonicalization map derived from unit specs.
    // Entries in this map are preferred renderings for matching dimensions.
    m_matchLookup = s_canonicalMatchLookup();

    // Additional preferred canonical renderings for composite dimensions that
    // are not represented by a single unit spec row.
    //
    // Important: these entries DO NOT mark dimensions as "never simplify".
    // They do the opposite: when a dimension matches, formatting prefers the
    // named/compound form below. Ambiguity exceptions are handled separately by
    // denyAutoCanonicalization() in findUnit().
    const auto addCanonical = [&](Quantity q, const QString& name) {
        q.cleanDimension();
        m_matchLookup.insert(q.getDimensionByQuantity(), Unit(name, q));
    };
    addCanonical(Units::volt()*Units::volt()*Units::ampere(), "volt² ampere");
    addCanonical(Units::volt()*Units::volt() / Units::ampere(), "volt² ampere⁻¹");
    addCanonical(Units::ohm()*Units::metre(), "ohm metre");
    addCanonical(Units::siemens() / Units::metre(), "siemens metre⁻¹");
    addCanonical(Units::siemens() / Units::metre() / Units::mole(), "siemens metre⁻¹ mole⁻¹");
    addCanonical(Units::coulomb() / Units::cubic_metre(), "coulomb metre⁻³");
    addCanonical(Units::coulomb() / Units::square_metre(), "coulomb metre⁻²");
    addCanonical(Units::coulomb() / Units::kilogram(), "coulomb kilogram⁻¹");
    addCanonical(Units::farad() / Units::metre(), "farad metre⁻¹");
    addCanonical(Units::henry() / Units::metre(), "henry metre⁻¹");
    addCanonical(Quantity(1) / Units::metre() / Units::tesla(), "metre⁻¹ tesla⁻¹");
    addCanonical(Units::joule() / Units::kilogram() / Units::kelvin(), "joule kilogram⁻¹ kelvin⁻¹");
    addCanonical(Units::joule() / Units::mole() / Units::kelvin(), "joule mole⁻¹ kelvin⁻¹");
    addCanonical(Units::mole() / Units::second() / Units::cubic_metre(), "mole second⁻¹ metre⁻³");
    addCanonical(Units::newton() / Units::metre(), "newton metre⁻¹");
    addCanonical(Units::pascal() * Units::second(), "pascal second");
    addCanonical(Units::volt() / Units::metre(), "volt metre⁻¹");
    addCanonical(Units::watt() / Units::metre() / Units::kelvin(), "watt metre⁻¹ kelvin⁻¹");
    addCanonical(Units::watt() / Units::square_metre(), "watt/metre²");
    addCanonical(Units::joule() / Units::kelvin(), "joule/kelvin");
    addCanonical(Units::joule() / Units::kilogram(), "joule/kilogram");
    addCanonical(Units::kilogram()*Units::square_metre()*Units::volt() / (Units::second()*Units::second()*Units::second()*Units::second()), "kilogram metre² volt second⁻⁴");
}

// Resolves and formats the best unit display for a quantity dimension:
// prefers canonical named units, otherwise renders composed factors.
void Units::findUnit(Quantity& q, bool chooseReadablePrefix)
{
    struct ExplicitAngleFactorInfo {
        bool hasFactor = false;
        Rational exponent = Rational(0);
        AngleUnitKind preferredKind = AngleUnitKind::None;
    };
    const auto explicitAngleFactorInfo = [](const QString& text) {
        ExplicitAngleFactorInfo info;
        if (text.isEmpty())
            return info;
        int sign = 1;
        QString token;
        auto flushToken = [&]() {
            if (token.isEmpty())
                return;
            QString factor = token.trimmed();
            token.clear();
            if (factor.isEmpty())
                return;
            int exponentStart = factor.size();
            bool hasExponent = false;
            int exponent = parseTrailingExponent(factor, &exponentStart, &hasExponent);
            QString base = factor.left(exponentStart).trimmed();
            while (!base.isEmpty()
                   && (UnicodeChars::isSuperscriptDigit(base.at(base.size() - 1))
                       || UnicodeChars::isSuperscriptSign(base.at(base.size() - 1))))
            {
                base.chop(1);
            }
            if (base.isEmpty())
                return;
            const AngleUnitKind kind = angleUnitKindFromName(base);
            if (kind == AngleUnitKind::None)
                return;
            info.hasFactor = true;
            if (info.preferredKind == AngleUnitKind::None)
                info.preferredKind = kind;
            if (!hasExponent)
                exponent = 1;
            info.exponent += Rational(sign * exponent);
        };
        for (int i = 0; i < text.size(); ++i) {
            const QChar ch = text.at(i);
            const bool isUnitChar =
                UnicodeChars::isUnitIdentifierChar(ch)
                || UnicodeChars::isSuperscriptDigit(ch)
                || UnicodeChars::isSuperscriptSign(ch);
            if (isUnitChar) {
                token += ch;
                continue;
            }
            flushToken();
            if (ch == MathDsl::DivOp)
                sign = -1;
        }
        flushToken();
        return info;
    };

    const QString originalUnitName = q.unitName();
    QString unit_name = "";
    CNumber unit(1);
    q.cleanDimension();

    if (m_matchLookup.isEmpty())
        initTable();

    const QMap<UnitQuantity, Rational> dim = q.getDimensionByQuantity();
    const ExplicitAngleFactorInfo angleInfo = explicitAngleFactorInfo(originalUnitName);
    const bool preserveExplicitAngleFactor =
        !originalUnitName.isEmpty()
        && !q.isDimensionless()
        && angleInfo.hasFactor
        && !angleInfo.exponent.isZero();
    // Policy: only auto-canonicalize dimensions that map to a single,
    // overwhelmingly standard named unit without major semantic collision.
    // Example: N·m is intentionally kept explicit in multiplication code
    // (see Quantity::operator*) and only becomes J on explicit conversion.
    // These denylist entries intentionally keep expressions expanded to
    // avoid silently choosing one meaning among multiple valid ones.
    const auto denyAutoCanonicalization = [&](const QString& candidateName,
                                              const QMap<UnitQuantity, Rational>& candidateDim) {
        auto makeDim = [](std::initializer_list<std::pair<UnitQuantity, int>> items) {
            QMap<UnitQuantity, Rational> d;
            for (const auto& item : items)
                d.insert(item.first, Rational(item.second));
            return d;
        };

        static const QMap<UnitQuantity, Rational> perSecondDim =
            makeDim({{UnitQuantity::Time, -1}});
        static const QMap<UnitQuantity, Rational> specificEnergyDim =
            makeDim({{UnitQuantity::Length, 2}, {UnitQuantity::Time, -2}});
        static const QMap<UnitQuantity, Rational> molePerSecondDim =
            makeDim({{UnitQuantity::AmountOfSubstance, 1}, {UnitQuantity::Time, -1}});

        const QString name = candidateName.toLower();
        if ((name == unitName(UnitId::Hertz) || name == unitName(UnitId::Becquerel))
            && candidateDim == perSecondDim)
        {
            return true;
        }
        if ((name == unitName(UnitId::Gray) || name == unitName(UnitId::Sievert))
            && candidateDim == specificEnergyDim)
        {
            return true;
        }
        // mol/s is far more often a molar flow than a catalytic activity. A
        // typed kat keeps its own name.
        if (name == unitName(UnitId::Katal) && candidateDim == molePerSecondDim)
            return true;
        return false;
    };

    const auto isSpeedDimension = [](const QMap<UnitQuantity, Rational>& dimension) {
        return dimension.size() == 2
               && dimension.value(UnitQuantity::Length) == Rational(1)
               && dimension.value(UnitQuantity::Time) == Rational(-1);
    };
    const auto tryNamedSpeedDisplayUnit = [&](QString* displayUnitName,
                                              CNumber* displayUnitValue) {
        static const QList<UnitId> candidates = {
            UnitId::MilePerHour,
            UnitId::KilometrePerHour,
            UnitId::Knot
        };
        for (const UnitId id : candidates) {
            const QString name = unitName(id);
            const Quantity value = unitValue(id);
            if (value.numericValue() != q.numericValue())
                continue;
            if (displayUnitName)
                *displayUnitName = name;
            if (displayUnitValue)
                *displayUnitValue = value.numericValue();
            return true;
        }
        return false;
    };
    const auto tryReadablePrefixedDisplayUnit = [&]() {
        if (!q.numericValue().isNearReal())
            return false;
        if (dim.isEmpty())
            return false;

        struct Candidate {
            QString name;
            CNumber value;
            ReadableUnitScore score;
        };

        const HNumber baseValue = q.numericValue().real;
        const QHash<UnitId, UnitSpec>& specs = s_unitSpecs();
        bool canonicalAlreadyReadable = false;
        Candidate best;

        const auto considerCandidate = [&](const QString& name, const Quantity& value) {
            if (name.isEmpty())
                return;
            Quantity candidate(value);
            candidate.cleanDimension();
            const QMap<UnitQuantity, Rational> candidateDim = candidate.getDimensionByQuantity();
            if (candidateDim != dim || denyAutoCanonicalization(name, candidateDim))
                return;
            const ReadableUnitScore candidateScore = readableUnitScore(
                baseValue,
                candidate.numericValue());
            if (candidateScore.bucket != 0)
                return;
            if (best.name.isEmpty() || isBetterReadableUnitScore(candidateScore, best.score))
                best = Candidate{name, candidate.numericValue(), candidateScore};
        };

        for (const UnitId id : s_unitSpecOrder()) {
            const UnitSpec& spec = specs.value(id);
            if (spec.prefixPolicy == NoPrefixes || !spec.linearValue || spec.affine.toBase)
                continue;
            // CGS units appear only when the user asks for them.
            if (spec.family == UnitFamily::Cgs)
                continue;
            // Wh and Ah come only from W·h and A·h, and VA and var only from
            // values that use them, never from a dimension alone.
            if (id == UnitId::WattHour || id == UnitId::AmpereHour
                || id == UnitId::VoltAmpere || id == UnitId::VoltAmpereReactive)
            {
                continue;
            }

            Quantity baseUnitValue = spec.linearValue();
            baseUnitValue.cleanDimension();
            const QMap<UnitQuantity, Rational> candidateDim = baseUnitValue.getDimensionByQuantity();
            if (candidateDim != dim || denyAutoCanonicalization(spec.name, candidateDim))
                continue;

            if ((spec.family == UnitFamily::SiBase || spec.family == UnitFamily::SiDerived)
                && readableUnitScore(baseValue, baseUnitValue.numericValue()).bucket == 0)
            {
                canonicalAlreadyReadable = true;
            }

            if (spec.family != UnitFamily::SiBase && spec.family != UnitFamily::SiDerived)
                considerCandidate(spec.symbol.isEmpty() ? spec.name : spec.symbol, baseUnitValue);

            // Area and volume have explicit prefixed units, but generating
            // prefixes from m²/m³ changes powers by the exponent and produces
            // surprising display choices for ordinary square/cubic units.
            if (id == UnitId::SquareMetre || id == UnitId::CubicMetre || id == UnitId::Kilogram)
                continue;

            for (const PrefixSpec& prefix : s_siPrefixes()) {
                if (prefix.power % 3 != 0)
                    continue;
                if (id == UnitId::Second && prefix.power > 0)
                    continue;
                // Mass never goes above kg; litres stay between µL and ML.
                if (id == UnitId::Gram && prefix.power > 3)
                    continue;
                if (id == UnitId::Litre && (prefix.power < -6 || prefix.power > 6))
                    continue;
                if (!unitPrefixPolicyAllows(spec.prefixPolicy, prefix))
                    continue;
                if (spec.symbol.isEmpty()
                    || !shouldAddSiPrefixedShortAlias(prefix.symbol, spec.symbol))
                {
                    continue;
                }
                considerCandidate(prefix.symbol + spec.symbol, prefix.value * baseUnitValue);
            }
        }

        if (canonicalAlreadyReadable || best.name.isEmpty())
            return false;

        q.setDisplayUnit(best.value, best.name);
        return true;
    };
    if (isSpeedDimension(dim))
    {
        QString speedUnitName;
        CNumber speedUnitValue;
        if (tryNamedSpeedDisplayUnit(&speedUnitName, &speedUnitValue)) {
            q.setDisplayUnit(speedUnitValue, speedUnitName);
            return;
        }
        if (!originalUnitName.isEmpty() && originalUnitName.contains(MathDsl::DivOp)) {
            q.setDisplayUnit(q.numericValue(), originalUnitName);
            return;
        }
    }
    if (chooseReadablePrefix && tryReadablePrefixedDisplayUnit())
        return;
    if (dim.size() == 1
        && dim.value(UnitQuantity::Mass) == Rational(1)
        && q.hasUnit()
        && q.numericValue().isNearReal()
        && q.unit().isNearReal())
    {
        HNumber kilogramValue = q.numericValue().real;
        if (kilogramValue < HNumber(0))
            kilogramValue = -kilogramValue;
        if (kilogramValue >= HNumber(1) && kilogramValue < HNumber(1000)) {
            q.setDisplayUnit(CNumber(1), unitName(UnitId::Kilogram));
            return;
        }
    }
    // For denylisted dimensions, keep the base or compound form below instead
    // of forcing a potentially ambiguous derived-unit name.
    const bool useMatchedName = m_matchLookup.contains(dim)
        && !preserveExplicitAngleFactor
        && !denyAutoCanonicalization(m_matchLookup.value(dim).name, dim);
    if (useMatchedName) {
        Unit temp(m_matchLookup[dim]);
        if (runtimeUnitNegativeExponentStyle() == UnitDisplay::NegativeExponentSuperscript)
            temp.name = applySuperscriptStyleToUnitName(temp.name);
        q.setDisplayUnit(temp.value.numericValue(), temp.name);
    } else {
        const auto superscriptFromExponent = [](const Rational& value) {
            QString exponent = value.toString();
            if (exponent.contains('/'))
                exponent = QString(MathDsl::PowOp) + QString(MathDsl::GroupStart) + exponent + MathDsl::GroupEnd;
            else if (exponent == "1")
                exponent = "";
            else
                exponent = QString(MathDsl::PowOp) + exponent;

            if (exponent.startsWith(MathDsl::PowOp)
                && !exponent.contains(MathDsl::GroupStart))
            {
                QString superscript;
                superscript.reserve(exponent.size());
                for (int i = 1; i < exponent.size(); ++i) {
                    const QChar ch = exponent.at(i);
                    if (ch == MathDsl::SubOpAl1) {
                        superscript += MathDsl::PowNeg;
                    } else if (ch == QLatin1Char('+')) {
                        superscript += MathDsl::PowPos;
                    } else if (ch >= MathDsl::Dig0 && ch <= MathDsl::Dig9) {
                        superscript += MathDsl::asciiDigitToSuperscript(ch);
                    } else {
                        return exponent;
                    }
                }
                if (!superscript.isEmpty())
                    return superscript;
            }
            return exponent;
        };

        struct UnitFactor {
            QString name;
            Rational exponent;
        };

        QList<UnitFactor> factors;
        const auto appendFactor = [&](const QString& name, const Rational& exponent) {
            factors.append(UnitFactor{name, exponent});
        };
        if (preserveExplicitAngleFactor) {
            const auto compositeAngleDisplayName = [](AngleUnitKind kind) {
                if (kind == AngleUnitKind::Radian)
                    return unitName(UnitId::Radian);
                if (kind == AngleUnitKind::Gradian)
                    return UnitSymbol::Gradian;
                if (kind == AngleUnitKind::Turn)
                    return UnitSymbol::Turn;
                return UnitAltSymbol::Degree1;
            };
            appendFactor(compositeAngleDisplayName(angleInfo.preferredKind), angleInfo.exponent);
            const Quantity explicitAngleScale = angleUnitValueForMode(
                angleInfo.preferredKind == AngleUnitKind::None
                    ? AngleUnitKind::Degree
                    : angleInfo.preferredKind,
                s_runtimeAngleModeForUnits);
            const QByteArray exponentText = angleInfo.exponent.toString().toLatin1();
            unit *= HMath::raise(explicitAngleScale.numericValue().real,
                                 HNumber(exponentText.constData()));
        }

        // Prefer recognizable derived SI units before base-unit fallback.
        QMap<UnitQuantity, Rational> remaining = q.getDimensionByQuantity();
        static const QList<Unit> derivedCandidates = {
            Unit(unitName(UnitId::Tesla), unitValue(UnitId::Tesla)),
            Unit(unitName(UnitId::Weber), unitValue(UnitId::Weber)),
            Unit(unitName(UnitId::Henry), unitValue(UnitId::Henry)),
            Unit(unitName(UnitId::Farad), unitValue(UnitId::Farad)),
            Unit(unitName(UnitId::Ohm), unitValue(UnitId::Ohm)),
            Unit(unitName(UnitId::Siemens), unitValue(UnitId::Siemens)),
            Unit(unitName(UnitId::Volt), unitValue(UnitId::Volt)),
            Unit(unitName(UnitId::Coulomb), unitValue(UnitId::Coulomb)),
            Unit(unitName(UnitId::Joule), unitValue(UnitId::Joule)),
            Unit(unitName(UnitId::Newton), unitValue(UnitId::Newton)),
            Unit(unitName(UnitId::Pascal), unitValue(UnitId::Pascal)),
            Unit(unitName(UnitId::Watt), unitValue(UnitId::Watt)),
            Unit(unitName(UnitId::Hertz), unitValue(UnitId::Hertz)),
            Unit(unitName(UnitId::Becquerel), unitValue(UnitId::Becquerel)),
            Unit(unitName(UnitId::Gray), unitValue(UnitId::Gray)),
            Unit(unitName(UnitId::Sievert), unitValue(UnitId::Sievert)),
            Unit(unitName(UnitId::Katal), unitValue(UnitId::Katal)),
            Unit(unitName(UnitId::Lumen), unitValue(UnitId::Lumen)),
            Unit(unitName(UnitId::Lux), unitValue(UnitId::Lux)),
            Unit(unitName(UnitId::Steradian), unitValue(UnitId::Steradian))
        };
        const QString lumenName = unitName(UnitId::Lumen);

        bool progress = true;
        while (progress) {
            progress = false;
            for (const Unit& candidate : derivedCandidates) {
                Quantity qc(candidate.value);
                qc.cleanDimension();
                const auto cdim = qc.getDimensionByQuantity();
                if (cdim.isEmpty()
                    || (cdim.size() < 2 && candidate.name != lumenName))
                    continue;

                bool firstRatio = true;
                Rational ratio;
                bool fits = true;
                for (auto it = cdim.constBegin(); it != cdim.constEnd(); ++it) {
                    if (!remaining.contains(it.key())) {
                        fits = false;
                        break;
                    }
                    const Rational rv = remaining.value(it.key());
                    const Rational cv = it.value();
                    Rational r(rv.numerator() * cv.denominator(),
                               rv.denominator() * cv.numerator());
                    if (firstRatio) {
                        ratio = r;
                        firstRatio = false;
                    } else if (r != ratio) {
                        fits = false;
                        break;
                    }
                }

                if (!fits || firstRatio || ratio.isZero() || ratio.denominator() != 1)
                    continue;

                const Rational ratioInt(ratio.numerator(), 1);
                for (auto it = cdim.constBegin(); it != cdim.constEnd(); ++it) {
                    const UnitQuantity key = it.key();
                    remaining[key] -= ratioInt * it.value();
                    if (remaining[key].isZero())
                        remaining.remove(key);
                }
                if (!denyAutoCanonicalization(candidate.name, qc.getDimensionByQuantity()))
                    appendFactor(candidate.name, ratioInt);
                else {
                    // Keep base-unit expansion for denied automatic canonicalizations.
                    // Revert the tentative reduction and continue searching.
                    for (auto it = cdim.constBegin(); it != cdim.constEnd(); ++it) {
                        const UnitQuantity key = it.key();
                        remaining[key] += ratioInt * it.value();
                        if (remaining[key].isZero())
                            remaining.remove(key);
                    }
                    continue;
                }
                progress = true;
                break;
            }
        }

        auto appendDimension = [&](UnitQuantity key, const Rational& value) {
            const QString baseUnitName = s_baseUnitCanonicalNameForQuantity(key);
            if (!baseUnitName.isEmpty())
                appendFactor(baseUnitName, value);
            else {
                const QString dimensionKey = unitQuantityDimensionKey(key);
                appendFactor(!dimensionKey.isEmpty() ? dimensionKey : QStringLiteral("dimension"), value);
            }
        };

        // Keep auto-generated base-unit products in canonical output order:
        // kilogram, metre, second, ampere, kelvin, mole, candela, information.
        // (Angle units such as radian/steradian are represented explicitly when used.)
        QSet<UnitQuantity> handledDimensions;
        for (const UnitQuantity key : s_baseDimensionOutputOrder()) {
            if (!remaining.contains(key))
                continue;
            appendDimension(key, remaining.value(key));
            handledDimensions.insert(key);
        }
        for (auto i = remaining.constBegin(); i != remaining.constEnd(); ++i) {
            if (!handledDimensions.contains(i.key()))
                appendDimension(i.key(), i.value());
        }

        // Readability optimization for mixed electro-mechanical dimensions:
        // when both electrical current and mass are present, prefer a compact
        // representation in terms of C and J (plus minimal base leftovers)
        // when that is clearly shorter than base-heavy decomposition.
        const auto exponentComplexity = [](const Rational& exponent) {
            const int n = qAbs(exponent.numerator());
            const int d = exponent.denominator();
            return d == 1 ? n : (n + d);
        };
        const auto factorPenalty = [exponentComplexity](const UnitFactor& factor) {
            const UnitId factorId = unitIdForName(factor.name);
            const auto specIt = s_unitSpecs().constFind(factorId);
            const bool isBase =
                specIt != s_unitSpecs().constEnd()
                && specIt.value().family == UnitFamily::SiBase;
            const int unitWeight = isBase ? 6 : 2;
            return unitWeight * exponentComplexity(factor.exponent);
        };
        const auto scoreFactors = [&](const QList<UnitFactor>& candidateFactors) {
            int score = 0;
            for (const UnitFactor& factor : candidateFactors)
                score += factorPenalty(factor);
            score += candidateFactors.size() * 2;
            return score;
        };

        const Rational zero(0);
        const Rational two(2);
        const Rational currentExp = dim.value(UnitQuantity::ElectricCurrent, zero);
        const Rational massExp = dim.value(UnitQuantity::Mass, zero);
        if (!currentExp.isZero()
            && !massExp.isZero()
            && currentExp.denominator() == 1
            && massExp.denominator() == 1)
        {
            const Rational lengthExp = dim.value(UnitQuantity::Length, zero);
            const Rational timeExp = dim.value(UnitQuantity::Time, zero);
            if (lengthExp.denominator() == 1 && timeExp.denominator() == 1) {
                QList<UnitFactor> compactFactors;
                compactFactors.reserve(factors.size());

                compactFactors.append(UnitFactor{unitName(UnitId::Coulomb), currentExp});
                compactFactors.append(UnitFactor{unitName(UnitId::Joule), massExp});

                const Rational residualLength = lengthExp - (two * massExp);
                const Rational residualTime = timeExp - currentExp + (two * massExp);
                if (!residualLength.isZero())
                    compactFactors.append(UnitFactor{unitName(UnitId::Metre), residualLength});
                if (!residualTime.isZero())
                    compactFactors.append(UnitFactor{unitName(UnitId::Second), residualTime});

                for (auto it = dim.constBegin(); it != dim.constEnd(); ++it) {
                    const UnitQuantity key = it.key();
                    const bool isCoreCompactDimension =
                        key == UnitQuantity::ElectricCurrent
                        || key == UnitQuantity::Mass
                        || key == UnitQuantity::Length
                        || key == UnitQuantity::Time;
                    if (isCoreCompactDimension)
                        continue;
                    if (!it.value().isZero()) {
                        const QString baseUnitName = s_baseUnitCanonicalNameForQuantity(key);
                        const QString dimensionKey = unitQuantityDimensionKey(key);
                        const QString factorName = !baseUnitName.isEmpty()
                            ? baseUnitName
                            : (!dimensionKey.isEmpty()
                               ? dimensionKey
                               : QStringLiteral("dimension"));
                        compactFactors.append(UnitFactor{factorName, it.value()});
                    }
                }

                // Keep deterministic order: C, J, then leftovers in canonical
                // base-dimension order and finally unknown dimensions.
                const auto orderIndex = [](const QString& name) {
                    if (name == unitName(UnitId::Coulomb)) return 0;
                    if (name == unitName(UnitId::Joule)) return 1;
                    const auto& order = s_baseDimensionOutputOrder();
                    for (const UnitQuantity quantity : order) {
                        if (name == s_baseUnitCanonicalNameForQuantity(quantity))
                            return s_baseDimensionOutputOrderIndex(quantity);
                    }
                    return 100;
                };
                std::sort(compactFactors.begin(), compactFactors.end(),
                          [&](const UnitFactor& a, const UnitFactor& b) {
                              const int ao = orderIndex(a.name);
                              const int bo = orderIndex(b.name);
                              if (ao != bo)
                                  return ao < bo;
                              return a.name < b.name;
                          });

                if (scoreFactors(compactFactors) < scoreFactors(factors))
                    factors = compactFactors;
            }
        }

        if (runtimeUnitNegativeExponentStyle() == UnitDisplay::NegativeExponentSuperscript) {
            QStringList terms;
            for (const UnitFactor& factor : factors)
                terms << (factor.name + superscriptFromExponent(factor.exponent));
            unit_name = MathDsl::QuantSp + terms.join(QString(MathDsl::MulDotOp));
        } else {
            QStringList numeratorTerms;
            QStringList denominatorTerms;
            for (const UnitFactor& factor : factors) {
                if (factor.exponent > zero) {
                    numeratorTerms << (factor.name + superscriptFromExponent(factor.exponent));
                } else if (factor.exponent < zero) {
                    const Rational absExponent(-factor.exponent.numerator(),
                                               factor.exponent.denominator());
                    denominatorTerms << (factor.name + superscriptFromExponent(absExponent));
                }
            }

            const QString numeratorText = numeratorTerms.join(QString(MathDsl::MulDotOp));
            const QString denominatorText = denominatorTerms.join(QString(MathDsl::MulDotOp));
            if (!numeratorTerms.isEmpty() && !denominatorTerms.isEmpty()) {
                unit_name = MathDsl::QuantSp + numeratorText + MathDsl::DivOp;
                if (denominatorTerms.size() > 1)
                    unit_name += MathDsl::GroupStart + denominatorText + MathDsl::GroupEnd;
                else
                    unit_name += denominatorText;
            } else if (!numeratorTerms.isEmpty()) {
                unit_name = MathDsl::QuantSp + numeratorText;
            } else if (!denominatorTerms.isEmpty()) {
                // Keep inverse-only units in exponent form (s⁻¹, m⁻¹⋅s⁻², ...).
                QStringList inverseTerms;
                for (const UnitFactor& factor : factors) {
                    if (factor.exponent < zero)
                        inverseTerms << (factor.name + superscriptFromExponent(factor.exponent));
                }
                unit_name = MathDsl::QuantSp + inverseTerms.join(QString(MathDsl::MulDotOp));
            }
        }

        q.setDisplayUnit(unit, unit_name.trimmed());
    }
}

namespace {

Quantity s_scaleUnitForPrefix(const Quantity& value, const PrefixSpec& prefix, UnitId id)
{
    // Registry values without a display unit only need numeric scaling.
    // The full product also checks display rules for user expressions.
    if (!value.hasUnit())
        return value * prefix.value.numericValue();
    // A base with a display unit names the prefixed unit by its own prefix,
    // as in kW or mg, so the typed prefix is the unit for calculations.
    Quantity scaled = prefix.value * value;
    const QString symbol = unitSiPrefixBaseSymbol(id);
    if (!symbol.isEmpty())
        scaled.setDisplayUnit(value.unit() * prefix.value.numericValue(), prefix.symbol + symbol);
    return scaled;
}

QStringList s_unitNameSpellings(const QString& name, const PrefixSpec* prefix)
{
    QStringList spellings{name};
    QString american = name;
    american.replace(QLatin1String("metre"), QLatin1String("meter"));
    american.replace(QLatin1String("litre"), QLatin1String("liter"));
    if (name == UnitName::Tonne)
        american = QStringLiteral("metric_ton");
    if (american != name)
        spellings.append(american);

    if (prefix && prefix->id == PrefixId::Deca) {
        const qsizetype count = spellings.size();
        for (qsizetype i = 0; i < count; ++i)
            spellings.append(QStringLiteral("deka") + spellings.at(i).mid(prefix->longName.size()));
    }
    return spellings;
}

QString s_pluralUnitName(const QString& name, UnitId id)
{
    // These names already serve as plurals.
    switch (id) {
    case UnitId::Gauss:
    case UnitId::Hertz:
    case UnitId::Horsepower:
    case UnitId::Lux:
    case UnitId::PoundsPerSqinch:
    case UnitId::Siemens:
    case UnitId::Stokes:
        return {};
    default:
        break;
    }

    // Inflect the noun before a qualifier, as in miles_per_hour and gallons_us.
    static const QSet<QString> qualifiers{
        QStringLiteral("per"), QStringLiteral("of"), QStringLiteral("celsius"),
        QStringLiteral("fahrenheit"), QStringLiteral("au"), QStringLiteral("imp"),
        QStringLiteral("jp"), QStringLiteral("us"), QStringLiteral("julian"),
        QStringLiteral("sidereal"), QStringLiteral("tropical"), QStringLiteral("oil"),
        QStringLiteral("beer")
    };
    QStringList words = name.split(QLatin1Char('_'));
    const auto qualifier = std::find_if(words.cbegin() + 1, words.cend(), [](const QString& word) {
        return qualifiers.contains(word);
    });
    const qsizetype nounIndex = qualifier - words.cbegin() - 1;
    QString& noun = words[nounIndex];
    if (noun == QLatin1String("foot")) {
        noun = QStringLiteral("feet");
    } else if (noun == QLatin1String("century") || noun.endsWith(QLatin1String("henry"))) {
        noun.chop(1);
        noun += QLatin1String("ies");
    } else {
        noun += noun == QLatin1String("inch") ? QLatin1String("es") : QLatin1String("s");
    }
    return words.join(QLatin1Char('_'));
}

// Register names without constructing quantities. Completion and identifier
// checks need this metadata even when no calculation uses a unit.
static UnitRegistry s_buildUnitRegistry()
{
    StartupDiagnostics::Scope timing("Build built-in unit registry");
    UnitRegistry registry;
    QList<UnitAliasSpec> unitAliasSpecs;
    QStringList spelledOutNames;
    const QHash<UnitId, UnitSpec>& specs = s_unitSpecs();
    unitAliasSpecs.reserve(specs.size());

    const auto addUnique = [&](const QString& name,
                               UnitDefinition definition,
                               const QString& localizedName = QString(),
                               bool prefixedIdentifier = false,
                               bool planeAngle = false) {
        if (name.isEmpty() || registry.definitionsByIdentifier.contains(name))
            return false;
        registry.definitionsByIdentifier.insert(name, definition);
        if (planeAngle)
            registry.angleIdentifiers.insert(name);
        if (!localizedName.isEmpty())
            registry.localizedByIdentifier.insert(name, localizedName);
        if (prefixedIdentifier)
            registry.prefixedIdentifiers.insert(name);
        return true;
    };

    const auto addLongName = [&](const QString& name, UnitDefinition definition,
                                 const QString& localized, bool keepPrefixedDisplay, bool planeAngle) {
        if (addUnique(name, definition, localized, keepPrefixedDisplay, planeAngle))
            spelledOutNames.append(name);
    };

    const auto localizedFromSpec = [](const UnitSpec& spec) {
        return spec.localized ? QString::fromUtf8(spec.localized) : QString();
    };

    const auto prefixedLocalizedName = [](const QString& prefix, const QString& base) -> QString {
        if (prefix.isEmpty() || base.isEmpty())
            return QString();
        return prefix + base;
    };

    StartupDiagnostics::Scope phaseTiming("Register built-in unit definitions");
    for (const UnitId id : s_unitSpecOrder()) {
        const UnitSpec& spec = specs.constFind(id).value();
        // Spec -> runtime registry:
        // canonical name/symbol/aliases are all registered from this single source.
        const QString localized = localizedFromSpec(spec);
        const bool planeAngle = spec.quantities.contains(UnitQuantity::PlaneAngle);
        addLongName(spec.name, {id}, localized, false, planeAngle);
        const QString symbol = spec.symbol;

        if (!symbol.isEmpty())
            addUnique(symbol, {id}, localized, false, planeAngle);
        for (const QString& alias : spec.aliases) {
            if (alias.isEmpty())
                continue;
            addUnique(alias, {id}, localized, false, planeAngle);
        }

        // Prefix generation currently consumes one alternate short alias
        // (the first alias entry), in addition to the canonical symbol.
        const QString primaryAlias = spec.aliases.isEmpty()
            ? QString()
            : spec.aliases.first();
        QString prefixLocalized = localized;
        if (!prefixLocalized.isEmpty())
            prefixLocalized[0] = prefixLocalized.at(0).toLower();
        unitAliasSpecs.append({
            id,
            spec.name,
            prefixLocalized,
            symbol,
            primaryAlias,
            spec.prefixPolicy,
            planeAngle
        });

        if (spec.affine.toBase && spec.affine.fromBase) {
            registry.affineByIdentifier.insert(spec.name, spec.affine);
            if (!symbol.isEmpty())
                registry.affineByIdentifier.insert(symbol, spec.affine);
            for (const QString& alias : spec.aliases) {
                if (alias.isEmpty())
                    continue;
                registry.affineByIdentifier.insert(alias, spec.affine);
            }
        }
    }

    // Automatic SI-prefixed aliases for every prefixable unit.
    // Example: kilo + m² => km², kilo + m³ => km³.
    // This is spec-driven via UnitAliasSpec built above from unit specs.
    phaseTiming.next("Generate SI-prefixed unit aliases");
    for (const PrefixSpec& prefix : s_siPrefixes()) {
        for (const UnitAliasSpec& unit : unitAliasSpecs) {
            if (!unitPrefixPolicyAllows(unit.prefixPolicy, prefix))
                continue;
            if (unit.id == UnitId::SquareMetre || unit.id == UnitId::CubicMetre)
                continue;
            const QString localized = prefixedLocalizedName(prefix.longName, unit.localized);
            const bool keepPrefixedDisplay = prefix.power > 0 && prefix.power < 3;
            // Long form: kilo + metre => kilometre
            addLongName(prefix.longName + unit.longName, {unit.id, &prefix}, localized, keepPrefixedDisplay, unit.planeAngle);
            if (!unit.shortName.isEmpty()
                && shouldAddSiPrefixedShortAlias(prefix.symbol, unit.shortName))
                // Symbol form: k + m => km; k + m² => km²; k + m³ => km³
                addUnique(prefix.symbol + unit.shortName, {unit.id, &prefix}, localized, keepPrefixedDisplay, unit.planeAngle);
            if (!unit.alternateShortName.isEmpty()
                && shouldAddSiPrefixedShortAlias(prefix.symbol, unit.alternateShortName))
                addUnique(prefix.symbol + unit.alternateShortName, {unit.id, &prefix}, localized, keepPrefixedDisplay, unit.planeAngle);
        }
    }

    // Automatic binary-prefixed aliases are generated from unit specs.
    // Standalone binary prefixes (kibi/mebi/...) are not registered as units.
    phaseTiming.next("Generate binary-prefixed unit aliases");
    for (const PrefixSpec& prefix : s_binaryPrefixes()) {
        for (const UnitAliasSpec& unit : unitAliasSpecs) {
            if (!unitPrefixPolicyAllows(unit.prefixPolicy, prefix, true))
                continue;
            const QString localized = prefixedLocalizedName(prefix.longName, unit.localized);
            addLongName(prefix.longName + unit.longName, {unit.id, &prefix}, localized, false, unit.planeAngle);
            if (!unit.shortName.isEmpty())
                addUnique(prefix.symbol + unit.shortName, {unit.id, &prefix}, localized, false, unit.planeAngle);
        }
    }

    // Register these after all existing names and symbols so those keep
    // their meaning if an alias would use the same text.
    phaseTiming.next("Register alternate spellings and plural unit names");
    for (const QString& canonical : spelledOutNames) {
        UnitDefinition definition = registry.definitionsByIdentifier.value(canonical);
        const QStringList spellings = s_unitNameSpellings(canonical, definition.prefix);
        definition.nameAliasTarget = canonical;
        QStringList acceptedSpellings{canonical};
        for (qsizetype i = 1; i < spellings.size(); ++i) {
            const QString& spelling = spellings.at(i);
            if (addUnique(spelling, definition)) {
                acceptedSpellings.append(spelling);
                registry.nameAliasesByIdentifier[canonical].append(spelling);
            }
        }
        definition.pluralAlias = true;
        for (const QString& spelling : acceptedSpellings) {
            const QString plural = s_pluralUnitName(spelling, definition.id);
            if (addUnique(plural, definition))
                registry.nameAliasesByIdentifier[canonical].append(plural);
        }
    }

    return registry;
}

const UnitRegistry& s_unitRegistry()
{
    static const UnitRegistry registry = s_buildUnitRegistry();
    return registry;
}

QHash<QMap<UnitQuantity, Rational>, Unit> s_canonicalMatchLookup()
{
    QHash<QMap<UnitQuantity, Rational>, Unit> lookup;
    const auto& specs = s_unitSpecs();
    for (const UnitId id : s_unitSpecOrder()) {
        const UnitSpec& spec = specs.constFind(id).value();
        // Build canonical dimension->unit lookup from declarative spec.
        // Keep only unambiguous SI base/derived rows and preserve first-in wins.
        if ((spec.family == UnitFamily::SiBase
             || spec.family == UnitFamily::SiDerived)
            && !spec.quantities.contains(UnitQuantity::Unspecified)
            && spec.quantities.size() == 1)
        {
            const UnitQuantity quantity = spec.quantities.first();
            // Keep ambiguous or purely notational units out of auto-canonicalization.
            if (quantity == UnitQuantity::PlaneAngle
                || quantity == UnitQuantity::SolidAngle
                || quantity == UnitQuantity::Frequency
                || quantity == UnitQuantity::Area
                || quantity == UnitQuantity::ActivityReferredToARadionuclide
                || quantity == UnitQuantity::AbsorbedDose
                || quantity == UnitQuantity::DoseEquivalent
                || quantity == UnitQuantity::Information)
            {
                continue;
            }
            Quantity canonicalValue = unitValue(id);
            canonicalValue.cleanDimension();
            const QMap<UnitQuantity, Rational> dim = canonicalValue.getDimensionByQuantity();
            if (!dim.isEmpty() && !lookup.contains(dim)) {
                lookup.insert(
                    dim,
                    Unit(spec.name, canonicalValue));
            }
        }
    }

    return lookup;
}

Quantity s_rawUnitValue(const UnitDefinition& definition)
{
    const Quantity value = unitValue(definition.id);
    return definition.prefix ? s_scaleUnitForPrefix(value, *definition.prefix, definition.id) : value;
}

void s_addUnitNameAliasValues(QHash<QString, Quantity>& values)
{
    const auto& definitions = s_unitRegistry().definitionsByIdentifier;
    for (auto it = definitions.constBegin(); it != definitions.constEnd(); ++it) {
        if (!it->nameAliasTarget.isEmpty())
            values.insert(it.key(), values.value(it->nameAliasTarget));
    }
}

} // namespace

bool Units::prefixedUnitIdentity(const QString& unitName, UnitId* base, int* prefixPower)
{
    const auto& definitions = s_unitRegistry().definitionsByIdentifier;
    const auto it = definitions.constFind(unitName.trimmed());
    if (it == definitions.constEnd() || !it->prefix)
        return false;
    if (base)
        *base = it->id;
    if (prefixPower)
        *prefixPower = it->prefix->power;
    return true;
}

bool Units::unitIdentity(const QString& identifier, UnitId* id, PrefixId* prefix)
{
    const auto& definitions = s_unitRegistry().definitionsByIdentifier;
    const auto it = definitions.constFind(identifier.trimmed());
    if (it == definitions.constEnd())
        return false;
    if (id)
        *id = it->id;
    if (prefix)
        *prefix = it->prefix ? it->prefix->id : PrefixId::Unknown;
    return true;
}

UnitId Units::canonicalUnitId(const UnitDimension& dimension)
{
    static const QHash<UnitDimension, UnitId> ids = [] {
        QHash<UnitDimension, UnitId> result;
        const auto lookup = s_canonicalMatchLookup();
        for (auto it = lookup.constBegin(); it != lookup.constEnd(); ++it) {
            const UnitId id = unitId(normalizeUnitName(it->name));
            // mol/s is more often a molar flow than a catalytic activity, so
            // findUnit never names it katal.
            if (id != UnitId::Unknown && id != UnitId::Katal)
                result.insert(it.key(), id);
        }
        return result;
    }();
    return ids.value(dimension, UnitId::Unknown);
}

const UnitDimension& Units::unitDimension(UnitId id)
{
    // Filled one unit at a time, so startup only pays for the units in use.
    // Entries are never removed, and std::unordered_map keeps references
    // valid when it grows.
    static std::unordered_map<int, UnitDimension> dimensions;
    static QMutex mutex;
    {
        const QMutexLocker locker(&mutex);
        const auto it = dimensions.find(int(id));
        if (it != dimensions.end())
            return it->second;
    }
    // Computed without the lock, as unit values come from arithmetic.
    Quantity value = unitValue(id);
    value.cleanDimension();
    const QMutexLocker locker(&mutex);
    return dimensions.emplace(int(id), value.getDimensionByQuantity()).first->second;
}

CNumber Units::unitScale(UnitId id)
{
    return unitValue(id).numericValue();
}

CNumber Units::prefixScale(PrefixId prefix)
{
    for (const PrefixSpec& spec : s_siPrefixes()) {
        if (spec.id == prefix)
            return spec.value.numericValue();
    }
    for (const PrefixSpec& spec : s_binaryPrefixes()) {
        if (spec.id == prefix)
            return spec.value.numericValue();
    }
    return CNumber(1);
}

bool Units::isCalculationOnlyUnitName(const QString& unitName)
{
    // A power such as ² keeps the identity of the unit, so km² counts as km.
    QString name = unitName.trimmed();
    while (!name.isEmpty()
           && (UnicodeChars::isSuperscriptDigit(name.back())
               || UnicodeChars::isSuperscriptSign(name.back())))
    {
        name.chop(1);
    }
    const UnitRegistry& registry = s_unitRegistry();
    auto it = registry.definitionsByIdentifier.constFind(name);
    if (it == registry.definitionsByIdentifier.constEnd())
        return false;
    if (!it->prefix)
        return it->id == UnitId::Minute || it->id == UnitId::Day || it->id == UnitId::Week;
    // Names with da or h, angles and information units kept their names
    // before; a prefix on a base with a display unit is named like kW.
    if (registry.prefixedIdentifiers.contains(name) || registry.angleIdentifiers.contains(name))
        return false;
    const Quantity base = unitValue(it->id);
    return !base.hasUnit()
        && !base.getDimensionByQuantity().contains(UnitQuantity::Information);
}

const QStringList& Units::builtInUnitIdentifiers()
{
    static const QStringList identifiers = [] {
        QStringList names = s_unitRegistry().definitionsByIdentifier.keys();
        names.sort();
        return names;
    }();
    return identifiers;
}

const QStringList& Units::builtInUnitCompletionIdentifiers()
{
    static const QStringList identifiers = [] {
        QStringList names;
        const auto& definitions = s_unitRegistry().definitionsByIdentifier;
        for (auto it = definitions.constBegin(); it != definitions.constEnd(); ++it) {
            if (!it->pluralAlias)
                names.append(it.key());
        }
        names.sort();
        return names;
    }();
    return identifiers;
}

QStringList Units::pluralUnitAliases(const QString& canonicalName)
{
    const UnitRegistry& registry = s_unitRegistry();
    QStringList aliases = registry.nameAliasesByIdentifier.value(canonicalName);
    aliases.removeIf([&](const QString& alias) {
        return !registry.definitionsByIdentifier.constFind(alias)->pluralAlias;
    });
    return aliases;
}

QString Units::resolveUnitNameAlias(const QString& identifier)
{
    const auto& definitions = s_unitRegistry().definitionsByIdentifier;
    const auto it = definitions.constFind(identifier);
    return it != definitions.constEnd() && !it->nameAliasTarget.isEmpty()
        ? it->nameAliasTarget : identifier;
}

bool Units::isBuiltInUnitIdentifier(const QString& identifier)
{
    return s_unitRegistry().definitionsByIdentifier.contains(identifier);
}

bool Units::tryGetBuiltInUnitValue(const QString& identifier, Quantity* valueOut)
{
    const auto& definitions = s_unitRegistry().definitionsByIdentifier;
    const auto it = definitions.constFind(identifier);
    if (it == definitions.constEnd())
        return false;
    if (valueOut)
        *valueOut = s_rawUnitValue(it.value());
    return true;
}

const QHash<QString, Quantity>& Units::builtInUnitValues()
{
    static const QHash<QString, Quantity> values = [] {
        StartupDiagnostics::Scope timing("Materialize all built-in unit values");
        QHash<QString, Quantity> result;
        const auto& definitions = s_unitRegistry().definitionsByIdentifier;
        result.reserve(definitions.size());
        for (auto it = definitions.constBegin(); it != definitions.constEnd(); ++it) {
            if (it->nameAliasTarget.isEmpty())
                result.insert(it.key(), s_rawUnitValue(it.value()));
        }
        s_addUnitNameAliasValues(result);
        return result;
    }();
    return values;
}

namespace {

Quantity s_displayUnitValue(const QString& identifier, const UnitDefinition& definition)
{
    Quantity value = s_rawUnitValue(definition);
    const UnitId id = definition.id;
    const UnitSpec& spec = s_unitSpecs().constFind(id).value();
    const bool isCanonicalIdentifier = identifier == spec.name;
    const bool isInformationUnit =
        value.getDimensionByQuantity().contains(UnitQuantity::Information);
    // A typed unit keeps its identity, so later calculations such as numval
    // and round use it: min stays min and Gy stays Gy, never J/kg.
    const bool isNonSiIdentifier =
        spec.family != UnitFamily::SiBase
        && spec.family != UnitFamily::SiDerived
        && id != UnitId::Second
        && id != UnitId::Minute
        && id != UnitId::Hour
        && id != UnitId::Day
        && id != UnitId::Week;
    const bool keepDisplayUnit =
        id == UnitId::Steradian
        || id == UnitId::Gray
        || id == UnitId::Sievert
        || id == UnitId::Katal
        || s_unitRegistry().prefixedIdentifiers.contains(identifier)
        || ((id == UnitId::Hertz
          || id == UnitId::Becquerel
          || id == UnitId::Pascal
          || id == UnitId::Newton
          || id == UnitId::Metre)
            && isCanonicalIdentifier)
        || isInformationUnit
        || isNonSiIdentifier;
    if (keepDisplayUnit)
        value.setDisplayUnit(value.numericValue(), identifier);

    // A typed SI prefix also keeps its identity, as in km or mA. These names
    // are for calculations only; see Units::isCalculationOnlyUnitName.
    if (!value.hasUnit()
        && definition.prefix
        && !s_unitRegistry().angleIdentifiers.contains(identifier))
    {
        const bool useSymbol = !spec.symbol.isEmpty()
            && shouldAddSiPrefixedShortAlias(definition.prefix->symbol, spec.symbol);
        value.setDisplayUnit(value.numericValue(),
                             useSymbol ? definition.prefix->symbol + spec.symbol : identifier);
    }

    // These symbols use a canonical display name. Affine aliases keep the
    // temperature spelling while their stored quantity remains in kelvin.
    static const QHash<QString, QString> displayNames = [] {
        QHash<QString, QString> names;
        for (UnitId id : {UnitId::Joule, UnitId::Watt, UnitId::Volt,
                          UnitId::Farad, UnitId::Henry, UnitId::Tesla,
                          UnitId::Newton, UnitId::Pascal, UnitId::Ohm,
                          UnitId::Second, UnitId::Hertz, UnitId::Becquerel})
            names.insert(unitSymbol(id), unitName(id));
        names.insert(unitName(UnitId::Ohm), unitName(UnitId::Ohm));
        // Time symbols keep their identity, like h. Long names such as
        // minute stay in seconds, as do sexagesimal values like 12:34.
        for (const QString& symbol : {UnitSymbol::Minute, UnitSymbol::Hour,
                                      UnitSymbol::Day, UnitSymbol::Week})
            names.insert(symbol, symbol);
        for (UnitId id : {UnitId::DegreeCelsius, UnitId::DegreeFahrenheit}) {
            const UnitSpec& spec = s_unitSpecs().constFind(id).value();
            names.insert(spec.name, spec.name);
            if (!spec.symbol.isEmpty())
                names.insert(spec.symbol, spec.symbol);
            for (const QString& alias : spec.aliases) {
                if (!alias.isEmpty())
                    names.insert(alias, spec.symbol.isEmpty() ? spec.name : spec.symbol);
            }
        }
        return names;
    }();
    const auto displayName = displayNames.constFind(identifier);
    if (displayName != displayNames.constEnd())
        value.setDisplayUnit(value.numericValue(), displayName.value());

    // A typed unit keeps its name for calculations, and its own factor for
    // the As typed display.
    value.setUnitOrigin(UnitOrigin::Typed);
    UnitFactor factor{};
    switch (TypedUnits::literalFactor(identifier, &factor)) {
    case TypedUnits::LiteralKind::Factor:
        value.setTypedUnit({factor});
        break;
    case TypedUnits::LiteralKind::Neutral:
        value.setTypedUnitState(TypedUnitState::Absent);
        break;
    case TypedUnits::LiteralKind::Unsupported:
        value.setTypedUnitState(TypedUnitState::Unsupported);
        break;
    }
    return value;
}

QHash<QString, Quantity> s_buildUnitDisplayLookup()
{
    StartupDiagnostics::Scope timing("Prepare built-in unit display lookup");
    QHash<QString, Quantity> lookup;
    const auto& definitions = s_unitRegistry().definitionsByIdentifier;
    lookup.reserve(definitions.size());
    for (auto it = definitions.constBegin(); it != definitions.constEnd(); ++it) {
        if (it->nameAliasTarget.isEmpty())
            lookup.insert(it.key(), s_displayUnitValue(it.key(), it.value()));
    }
    return lookup;
}

} // namespace

void Units::setRuntimeAngleMode(char angleMode)
{
    s_runtimeAngleModeForUnits = angleMode;
}

char Units::runtimeAngleMode()
{
    return s_runtimeAngleModeForUnits;
}

bool Units::tryGetBuiltInUnitQuantity(const QString& identifier, char angleMode,
                                     Quantity* valueOut)
{
    const UnitRegistry& registry = s_unitRegistry();
    const auto definition = registry.definitionsByIdentifier.constFind(identifier);
    if (definition == registry.definitionsByIdentifier.constEnd())
        return false;
    setRuntimeAngleMode(angleMode);
    if (!valueOut)
        return true;

    const QString& name = definition->nameAliasTarget.isEmpty() ? identifier : definition->nameAliasTarget;
    static QHash<QString, Quantity> ordinaryValues;
    static QHash<QString, Quantity> angleValues;
    static char cachedAngleMode = '\0';
    const bool angleDependent = registry.angleIdentifiers.contains(name)
        || definition.value().id == UnitId::RevolutionPerMinute;
    auto& cache = angleDependent ? angleValues : ordinaryValues;
    if (angleDependent && cachedAngleMode != angleMode) {
        angleValues.clear();
        cachedAngleMode = angleMode;
    }
    auto cached = cache.constFind(name);
    if (cached == cache.constEnd()) {
        StartupDiagnostics::Scope timing("Initialize requested built-in unit");
        Quantity value;
        if (angleDependent
            && tryGetPrefixedExplicitAngleUnitValueForMode(name, angleMode, &value)) {
            // Prefixed arcsecond aliases take precedence over the plain-angle
            // spelling, matching the complete lookup table.
        } else if (definition.value().id == UnitId::RevolutionPerMinute) {
            value = angleUnitValueForMode(AngleUnitKind::Turn, angleMode) / Units::minute();
            value.setDisplayUnit(value.unit(),
                                 composeAnglePerSecondUnitName(angleModeUnitSymbol(angleMode)));
        } else {
            const AngleUnitKind kind = angleDependent
                ? angleUnitKindFromName(name) : AngleUnitKind::None;
            value = kind != AngleUnitKind::None
                ? angleUnitValueForMode(kind, angleMode)
                : s_displayUnitValue(name, definition.value());
        }
        cached = cache.insert(name, value);
    }
    *valueOut = cached.value();
    return true;
}

QHash<QString, Quantity> Units::builtInUnitLookup(char angleMode)
{
    s_runtimeAngleModeForUnits = angleMode;
    // Display rules for non-angle units stay the same across angle modes.
    // QHash shares this table until the angle overrides detach the copy.
    static const QHash<QString, Quantity> displayLookup = s_buildUnitDisplayLookup();
    StartupDiagnostics::Scope timing("Apply angle mode to unit lookup");
    QHash<QString, Quantity> lookup = displayLookup;
    lookup.insert(unitName(UnitId::Radian), angleUnitValueForMode(AngleUnitKind::Radian, angleMode));
    lookup.insert(UnitSymbol::Radian, angleUnitValueForMode(AngleUnitKind::Radian, angleMode));
    lookup.insert(unitName(UnitId::Degree), angleUnitValueForMode(AngleUnitKind::Degree, angleMode));
    lookup.insert(UnitAltSymbol::Degree1, angleUnitValueForMode(AngleUnitKind::Degree, angleMode));
    lookup.insert(UnitSymbol::Degree, angleUnitValueForMode(AngleUnitKind::Degree, angleMode));
    lookup.insert(UnitName::Gradian, angleUnitValueForMode(AngleUnitKind::Gradian, angleMode));
    lookup.insert(UnitSymbol::Gradian, angleUnitValueForMode(AngleUnitKind::Gradian, angleMode));
    lookup.insert(UnitName::Turn, angleUnitValueForMode(AngleUnitKind::Turn, angleMode));
    lookup.insert(UnitSymbol::Turn, angleUnitValueForMode(AngleUnitKind::Turn, angleMode));
    lookup.insert(UnitName::Revolution, angleUnitValueForMode(AngleUnitKind::Turn, angleMode));
    lookup.insert(UnitSymbol::Revolution, angleUnitValueForMode(AngleUnitKind::Turn, angleMode));
    {
        Quantity rpm = angleUnitValueForMode(AngleUnitKind::Turn, angleMode) / Units::minute();
        const QString rpmDisplayName =
            composeAnglePerSecondUnitName(Units::angleModeUnitSymbol(angleMode));
        rpm.setDisplayUnit(rpm.unit(), rpmDisplayName);
        lookup.insert(unitName(UnitId::RevolutionPerMinute), rpm);
        lookup.insert(UnitSymbol::RevolutionPerMinute, rpm);
    }
    lookup.insert(unitName(UnitId::Arcminute), angleUnitValueForMode(AngleUnitKind::Arcminute, angleMode));
    lookup.insert(unitName(UnitId::Arcsecond), angleUnitValueForMode(AngleUnitKind::Arcsecond, angleMode));
    lookup.insert(unitName(UnitId::Milliarcsecond), angleUnitValueForMode(AngleUnitKind::Milliarcsecond, angleMode));
    lookup.insert(unitName(UnitId::Microarcsecond), angleUnitValueForMode(AngleUnitKind::Microarcsecond, angleMode));
    lookup.insert(UnitAltSymbol::Arcminute, angleUnitValueForMode(AngleUnitKind::Arcminute, angleMode));
    lookup.insert(UnitAltSymbol::Arcsecond, angleUnitValueForMode(AngleUnitKind::Arcsecond, angleMode));
    lookup.insert(UnitSymbol::Arcminute, angleUnitValueForMode(AngleUnitKind::Arcminute, angleMode));
    lookup.insert(UnitSymbol::Arcsecond, angleUnitValueForMode(AngleUnitKind::Arcsecond, angleMode));
    lookup.insert(UnitSymbol::Milliarcsecond, angleUnitValueForMode(AngleUnitKind::Milliarcsecond, angleMode));
    lookup.insert(UnitSymbol::Microarcsecond, angleUnitValueForMode(AngleUnitKind::Microarcsecond, angleMode));
    lookup.insert(UnitAltSymbol::MicroarcsecondAscii, angleUnitValueForMode(AngleUnitKind::Microarcsecond, angleMode));

    // Only angle identifiers can need a prefixed angle conversion. Avoid
    // testing every ordinary unit against the full list of SI prefixes.
    for (const QString& identifier : s_unitRegistry().angleIdentifiers) {
        Quantity prefixedAngleValue;
        if (tryGetPrefixedExplicitAngleUnitValueForMode(identifier, angleMode, &prefixedAngleValue))
            lookup.insert(identifier, prefixedAngleValue);
    }

    // Aliases share the canonical value after applying the angle mode.
    s_addUnitNameAliasValues(lookup);
    return lookup;
}

bool Units::isExplicitAngleUnitName(const QString& unitName)
{
    return angleUnitKindFromName(resolveUnitNameAlias(unitName.trimmed())) != AngleUnitKind::None;
}

bool Units::isAffineUnitName(const QString& unitName)
{
    const QString normalized = UnicodeChars::normalizeUnitSymbolAliases(unitName.trimmed());
    return !normalized.isEmpty()
        && s_unitRegistry().affineByIdentifier.contains(resolveUnitNameAlias(normalized));
}

bool Units::tryConvertAffineToBase(const QString& unitName,
                                   const HNumber& value,
                                   HNumber* baseValueOut)
{
    if (!baseValueOut)
        return false;

    const QString normalized = UnicodeChars::normalizeUnitSymbolAliases(unitName.trimmed());
    if (normalized.isEmpty())
        return false;
    const auto it = s_unitRegistry().affineByIdentifier.constFind(resolveUnitNameAlias(normalized));
    if (it == s_unitRegistry().affineByIdentifier.constEnd() || !it.value().toBase)
        return false;
    *baseValueOut = it.value().toBase(value);
    return true;
}

bool Units::tryConvertAffineFromBase(const QString& unitName,
                                     const HNumber& baseValue,
                                     HNumber* valueOut)
{
    if (!valueOut)
        return false;

    const QString normalized = UnicodeChars::normalizeUnitSymbolAliases(unitName.trimmed());
    if (normalized.isEmpty())
        return false;
    const auto it = s_unitRegistry().affineByIdentifier.constFind(resolveUnitNameAlias(normalized));
    if (it == s_unitRegistry().affineByIdentifier.constEnd() || !it.value().fromBase)
        return false;
    *valueOut = it.value().fromBase(baseValue);
    return true;
}

// Converts explicit-angle quantities to radians in-place and strips units.
bool Units::tryConvertExplicitAngleToRadians(Quantity* angle)
{
    if (!angle || !angle->hasUnit())
        return false;

    const AngleUnitKind unitKind = angleUnitKindFromName(angle->unitName());
    if (unitKind == AngleUnitKind::None)
        return false;

    if (unitKind == AngleUnitKind::Degree)
        *angle = DMath::deg2rad(*angle);
    else if (unitKind == AngleUnitKind::Gradian)
        *angle = DMath::gon2rad(*angle);
    else if (unitKind == AngleUnitKind::Turn)
        *angle *= Quantity(2) * DMath::pi();
    else if (unitKind == AngleUnitKind::Arcminute)
        *angle = DMath::deg2rad(*angle / Quantity(60));
    else if (unitKind == AngleUnitKind::Arcsecond)
        *angle = DMath::deg2rad(*angle / Quantity(3600));
    else if (unitKind == AngleUnitKind::Milliarcsecond)
        *angle = DMath::deg2rad(*angle / Quantity(3600000));
    else if (unitKind == AngleUnitKind::Microarcsecond)
        *angle = DMath::deg2rad(*angle / HNumber("3600000000"));

    angle->stripUnits();
    return true;
}

bool Units::tryConvertAngleToRadians(Quantity& angle, char defaultUnit)
{
    if (tryConvertExplicitAngleToRadians(&angle))
        return true;

    switch (defaultUnit) {
    case 'd':
    case 'g':
    case 't':
    case 'v':
        if (!angle.isReal())
            return false;
        break;
    default:
        return true;
    }

    if (defaultUnit == 'd')
        angle = DMath::deg2rad(angle);
    else if (defaultUnit == 'g')
        angle = DMath::gon2rad(angle);
    else
        angle *= Quantity(2) * DMath::pi();
    return true;
}

// x mod m, with the sign of x, for a positive integer m below 10^13.
// HNumber % does a long division whose length grows with the exponent of x
// and is refused as too expensive above a few hundred digits. Such an x has
// at most DECPRECISION + 3 significant digits, so it is q * 10^k for an
// integer q of about 90 digits, and x mod m = (q mod m) * (10^k mod m) mod m.
// Every product stays below m^2, so all steps are exact.
static HNumber exactRemainder(const HNumber& x, const HNumber& m)
{
    const int shift = x.decimalExponent() - 90;
    if (shift <= 0)
        return x % m;
    const HNumber q = HMath::scaleByPowerOfTen(x, -shift);
    HNumber power(1);
    HNumber base = HNumber(10) % m;
    for (int k = shift; k > 0; k >>= 1) {
        if (k & 1)
            power = (power * base) % m;
        base = (base * base) % m;
    }
    return ((q % m) * power) % m;
}

bool Units::tryReducePeriodicAngleToRadians(Quantity& angle, char defaultUnit, int* quarterTurns)
{
    *quarterTurns = 0;
    // One full turn in the unit of the angle's value, or nullptr for radians.
    const char* turn = angleUnitsPerTurn(angle.hasUnit() ? angleUnitKindFromName(angle.unitName())
                                                         : angleModeUnitKind(defaultUnit));
    if (!turn || !angle.isDimensionless() || !angle.isReal() || angle.isNan())
        return tryConvertAngleToRadians(angle, defaultUnit);

    // The remainder of a decimal by these steps is exact, while the scaling
    // by pi rounds. Scaling first lost digits: sin(1e76) in degrees had 7
    // correct digits, cos(90 - 1e-30) had 48, and sin(1e100) gave an error.
    // Exact results need an exact angle: an angle with an explicit unit that
    // differs from the angle mode, such as 1e76[deg] in radians mode, was
    // already scaled when it was read.
    const HNumber full(turn);
    const HNumber quarter = full / HNumber(4);
    HNumber value = exactRemainder(angle.numericValue().real, full);
    const HNumber quarters = HMath::round(value / quarter);
    value -= quarters * quarter;
    *quarterTurns = ((quarters.toInt() % 4) + 4) % 4;
    // At most an eighth of a turn remains, so the scaling keeps all digits.
    angle = Quantity(value * HNumber(2) * HMath::pi() / full);
    return true;
}

DEFINE_BASE_UNIT(metre)
DEFINE_BASE_UNIT(second)
DEFINE_BASE_UNIT(kilogram)
DEFINE_BASE_UNIT(ampere)
DEFINE_BASE_UNIT(mole)
DEFINE_BASE_UNIT(kelvin)
DEFINE_BASE_UNIT(candela)
DEFINE_BASE_UNIT(byte) // Internal primitive for the information dimension (not an SI base unit).

DEFINE_DERIVED_UNIT(newton, Units::metre() * Units::kilogram() / (Units::second()*Units::second()))
DEFINE_DERIVED_UNIT(hertz, Quantity(1) / Units::second())
DEFINE_DERIVED_UNIT(radian, Quantity(1))
DEFINE_DERIVED_UNIT(degree, HMath::pi() * Units::radian() / HNumber(180))
DEFINE_DERIVED_UNIT(gradian, HMath::pi() / HNumber(200))
DEFINE_DERIVED_UNIT(turn, HNumber(2) * HMath::pi() * Units::radian())
DEFINE_DERIVED_UNIT(revolution, HNumber(2) * HMath::pi() * Units::radian())
DEFINE_DERIVED_UNIT(arcminute, Units::degree() / HNumber(60))
DEFINE_DERIVED_UNIT(arcsecond, Units::arcminute() / HNumber(60))
DEFINE_DERIVED_UNIT(milliarcsecond, Units::milli() * Units::arcsecond())
DEFINE_DERIVED_UNIT(microarcsecond, Units::micro() * Units::arcsecond())
DEFINE_DERIVED_UNIT(pascal, Units::newton() / Units::square_metre())
DEFINE_DERIVED_UNIT(joule, Units::newton() * Units::metre())
DEFINE_DERIVED_UNIT(watt, Units::joule() / Units::second())
DEFINE_DERIVED_UNIT(coulomb, Units::ampere() * Units::second())
DEFINE_DERIVED_UNIT(volt, Units::watt() / Units::ampere())
DEFINE_DERIVED_UNIT(farad, Units::coulomb() / Units::volt())
DEFINE_DERIVED_UNIT(ohm, Units::volt() / Units::ampere())
DEFINE_DERIVED_UNIT(siemens, Units::ampere() / Units::volt())
DEFINE_DERIVED_UNIT(weber, Units::volt() * Units::second())
DEFINE_DERIVED_UNIT(tesla, Units::weber() / Units::square_metre())
DEFINE_DERIVED_UNIT(henry, Units::weber() / Units::ampere())
DEFINE_DERIVED_UNIT(becquerel, Quantity(1) / Units::second())
DEFINE_DERIVED_UNIT(gray, Units::joule() / Units::kilogram())
DEFINE_DERIVED_UNIT(sievert, Units::joule() / Units::kilogram())
DEFINE_DERIVED_UNIT(katal, Units::mole() / Units::second())
DEFINE_DERIVED_UNIT(steradian, Quantity(1))
DEFINE_DERIVED_UNIT(lumen, Units::candela()*Units::steradian())
DEFINE_DERIVED_UNIT(lux, Units::lumen()/Units::square_metre())
DEFINE_DERIVED_UNIT(electronvolt, HNumber("1.602176634e-19") * Units::joule())

DEFINE_DERIVED_UNIT(tonne, Units::mega() * Units::gram())
DEFINE_DERIVED_UNIT(gram, Units::milli() * Units::kilogram())
DEFINE_DERIVED_UNIT(pound, HNumber("0.45359237") * Units::kilogram()) // International avoirdupois.
DEFINE_DERIVED_UNIT(stone, HNumber(14) * Units::pound())
DEFINE_DERIVED_UNIT(ounce, Units::pound() / HNumber(16))
DEFINE_DERIVED_UNIT(grain, Units::pound() / HNumber(7000))
DEFINE_DERIVED_UNIT(short_ton, HNumber(2000) * Units::pound())
DEFINE_DERIVED_UNIT(long_ton, HNumber(2240) * Units::pound())

DEFINE_DERIVED_UNIT(atomic_mass_unit, HNumber("1.66053906892e-27") * Units::kilogram()) // CODATA 2022: https://physics.nist.gov/cgi-bin/cuu/Value?ukg
DEFINE_DERIVED_UNIT(carat, HNumber(200) * Units::milli()*Units::gram()) // Do not confuse with karat below.
DEFINE_DERIVED_UNIT(angstrom, HNumber("1e-10") * Units::metre() )

DEFINE_DERIVED_UNIT(astronomical_unit, HNumber("149597870700") * Units::metre()) // IAU 2012 Resolution B2.
DEFINE_DERIVED_UNIT(lightyear, Units::speed_of_light() * Units::julian_year())
DEFINE_DERIVED_UNIT(lightminute, Units::speed_of_light() * Units::minute())
DEFINE_DERIVED_UNIT(lightsecond, Units::speed_of_light() * Units::second())
DEFINE_DERIVED_UNIT(parsec, HNumber(648000)/HMath::pi() * Units::astronomical_unit()) // IAU 2015 Resolution B2.

DEFINE_DERIVED_UNIT(inch, HNumber("0.0254") * Units::metre()) // International inch.
DEFINE_DERIVED_UNIT(square_inch, Units::inch() * Units::inch())
DEFINE_DERIVED_UNIT(cubic_inch, Units::inch() * Units::inch() * Units::inch())
DEFINE_DERIVED_UNIT(foot, HNumber(12) * Units::inch())
DEFINE_DERIVED_UNIT(square_foot, Units::foot() * Units::foot())
DEFINE_DERIVED_UNIT(cubic_foot, Units::foot() * Units::foot() * Units::foot())
DEFINE_DERIVED_UNIT(yard, HNumber(36) * Units::inch())
DEFINE_DERIVED_UNIT(square_yard, Units::yard() * Units::yard())
DEFINE_DERIVED_UNIT(cubic_yard, Units::yard() * Units::yard() * Units::yard())
DEFINE_DERIVED_UNIT(mile, HNumber(1760) * Units::yard())
DEFINE_DERIVED_UNIT(square_mile, Units::mile() * Units::mile())
DEFINE_DERIVED_UNIT(cubic_mile, Units::mile() * Units::mile() * Units::mile())
DEFINE_DERIVED_UNIT(rod, HNumber("5.5") * Units::yard())
DEFINE_DERIVED_UNIT(furlong, HNumber(40) * Units::rod())
DEFINE_DERIVED_UNIT(fathom, HNumber(6) * Units::foot())
DEFINE_DERIVED_UNIT(nautical_mile, HNumber("1852") * Units::metre()) // UCUM: [nmi_i]

DEFINE_DERIVED_UNIT(square_metre, Units::metre() * Units::metre())
DEFINE_DERIVED_UNIT(hectare, HNumber(10000) * Units::square_metre())
DEFINE_DERIVED_UNIT(acre, Units::mile() * Units::mile() / HNumber(640))

DEFINE_DERIVED_UNIT(cubic_metre, Units::square_metre() * Units::metre())
DEFINE_DERIVED_UNIT(cubic_millimetre, Units::milli() * Units::milli() * Units::milli() * Units::cubic_metre())
DEFINE_DERIVED_UNIT(cubic_centimetre, Units::centi() * Units::centi() * Units::centi() * Units::cubic_metre())
DEFINE_DERIVED_UNIT(cubic_decimetre, Units::deci() * Units::deci() * Units::deci() * Units::cubic_metre())
DEFINE_DERIVED_UNIT(cubic_kilometre, Units::kilo() * Units::kilo() * Units::kilo() * Units::cubic_metre())
DEFINE_DERIVED_UNIT(square_millimetre, Units::milli() * Units::milli() * Units::square_metre())
DEFINE_DERIVED_UNIT(square_kilometre, Units::kilo() * Units::kilo() * Units::square_metre())
DEFINE_DERIVED_UNIT(litre, Units::milli() * Units::cubic_metre())
DEFINE_DERIVED_UNIT(gallon_us, HNumber("3.785411784") * Units::litre())
DEFINE_DERIVED_UNIT(gallon_imp, HNumber("4.54609") * Units::litre())
DEFINE_DERIVED_UNIT(quart_us, Units::gallon_us() / HNumber(4))
DEFINE_DERIVED_UNIT(quart_imp, Units::gallon_imp() / HNumber(4))
DEFINE_DERIVED_UNIT(pint_us, Units::gallon_us() / HNumber(8))
DEFINE_DERIVED_UNIT(pint_imp, Units::gallon_imp() / HNumber(8))
DEFINE_DERIVED_UNIT(gill_us, Units::pint_us() / HNumber(4))
DEFINE_DERIVED_UNIT(gill_imp, Units::pint_imp() / HNumber(4))
DEFINE_DERIVED_UNIT(fluid_ounce_us, Units::gallon_us() / HNumber(128))
DEFINE_DERIVED_UNIT(fluid_ounce_imp, Units::gallon_imp() / HNumber(160))
DEFINE_DERIVED_UNIT(fluid_dram_us, Units::fluid_ounce_us() / HNumber(8))
DEFINE_DERIVED_UNIT(fluid_dram_imp, Units::fluid_ounce_imp() / HNumber(8))
DEFINE_DERIVED_UNIT(barrel_oil, HNumber(42) * Units::gallon_us())
DEFINE_DERIVED_UNIT(barrel_beer_us, HNumber("31.5") * Units::gallon_us())
DEFINE_DERIVED_UNIT(teaspoon, HNumber(5) * Units::milli()*Units::litre())
DEFINE_DERIVED_UNIT(teaspoon_imp, Units::gallon_imp() / HNumber(768))
DEFINE_DERIVED_UNIT(teaspoon_us, Units::gallon_us() / HNumber(768))
DEFINE_DERIVED_UNIT(dessert_spoon, HNumber(10) * Units::milli()*Units::litre())
DEFINE_DERIVED_UNIT(tablespoon, HNumber(15) * Units::milli()*Units::litre())
DEFINE_DERIVED_UNIT(tablespoon_au, HNumber("0.02") * Units::litre())
DEFINE_DERIVED_UNIT(tablespoon_imp, Units::gallon_imp() / HNumber(256))
DEFINE_DERIVED_UNIT(tablespoon_us, Units::gallon_us() / HNumber(256))
DEFINE_DERIVED_UNIT(cup, HNumber(240) * Units::milli()*Units::litre())
DEFINE_DERIVED_UNIT(cup_imp, Units::gallon_imp() / HNumber(16))
DEFINE_DERIVED_UNIT(cup_jp, HNumber("0.2") * Units::litre())
DEFINE_DERIVED_UNIT(cup_us, Units::gallon_us() / HNumber(16))

DEFINE_DERIVED_UNIT(minute, HNumber(60) * Units::second())
DEFINE_DERIVED_UNIT(hour, HNumber(60) * Units::minute())
DEFINE_DERIVED_UNIT(day, HNumber(24) * Units::hour())
DEFINE_DERIVED_UNIT(week, HNumber(7) * Units::day())
DEFINE_DERIVED_UNIT(julian_year, HNumber("365.25") * Units::day())
DEFINE_DERIVED_UNIT(julian_century, HNumber(100) * Units::julian_year())
DEFINE_DERIVED_UNIT(tropical_year, HNumber("365.242190402") * Units::day()) // Approx.: changes over time due to Earth's precession.
DEFINE_DERIVED_UNIT(sidereal_year, HNumber("365.256363004") * Units::day()) // http://hpiers.obspm.fr/eop-pc/models/constants.html

DEFINE_DERIVED_UNIT(karat, Rational(1,24).toHNumber()) // Do not confuse with carat above.

DEFINE_DERIVED_UNIT(bar, HNumber("1e5") * Units::pascal())
DEFINE_DERIVED_UNIT(atmosphere, HNumber("1.01325") * Units::bar())
DEFINE_DERIVED_UNIT(torr, Units::atmosphere() / HNumber(760))
DEFINE_DERIVED_UNIT(pounds_per_sqinch, Units::pound() * Units::gravity() / (Units::inch()*Units::inch()))

DEFINE_DERIVED_UNIT(calorie, HNumber("4.184") * Units::joule()) // International Table calorie.
DEFINE_DERIVED_UNIT(kilocalorie, Units::kilo() * Units::calorie())
DEFINE_DERIVED_UNIT(british_thermal_unit, HNumber("1055.05585262") * Units::joule()) // International standard ISO 31-4
DEFINE_DERIVED_UNIT(quad, Units::peta() * Units::british_thermal_unit())

DEFINE_DERIVED_UNIT(nat, Units::bit() / HMath::ln(2))
DEFINE_DERIVED_UNIT(hartley, HMath::ln(10) * Units::nat())
DEFINE_DERIVED_UNIT(bit, Units::byte() / HNumber(8))

DEFINE_DERIVED_UNIT(gravity, HNumber("9.80665") * Units::newton() / Units::kilogram()) // 3rd CGPM (1901, CR 70).
DEFINE_DERIVED_UNIT(speed_of_light, HNumber(299792458) * Units::metre() / Units::second())
DEFINE_DERIVED_UNIT(speed_of_sound_STP, HNumber(331) * Units::metre()/Units::second())
DEFINE_DERIVED_UNIT(knot, Units::nautical_mile()/Units::hour())
DEFINE_DERIVED_UNIT(mile_per_hour, HNumber("1609.344") * Units::metre() / Units::hour())
DEFINE_DERIVED_UNIT(mile_per_gallon_us, s_fuelUnitValue(UnitId::MilePerGallonUs))
DEFINE_DERIVED_UNIT(mile_per_gallon_imp, s_fuelUnitValue(UnitId::MilePerGallonImp))
DEFINE_DERIVED_UNIT(litre_per_100km, s_fuelUnitValue(UnitId::LitrePer100Km))
DEFINE_DERIVED_UNIT(kilometre_per_hour, Units::kilo() * Units::metre() / Units::hour())
DEFINE_DERIVED_UNIT(revolution_per_minute, Units::revolution() / Units::minute())

DEFINE_DERIVED_UNIT(horsepower, HNumber(550) * Units::foot() * Units::pound() * Units::gravity() / Units::second()) // Imperial horsepower.
DEFINE_DERIVED_UNIT(kilowatt_hour, Units::kilo() * Units::watt() * Units::hour())
// Exact values: 3600 J, 3600 C, and 1 W for both VA and var.
DEFINE_DERIVED_UNIT(watt_hour, s_namedUnit(HNumber(3600) * Units::joule(), UnitSymbol::WattHour))
DEFINE_DERIVED_UNIT(ampere_hour, s_namedUnit(HNumber(3600) * Units::coulomb(), UnitSymbol::AmpereHour))
DEFINE_DERIVED_UNIT(volt_ampere, s_namedUnit(Units::watt(), UnitSymbol::VoltAmpere))
DEFINE_DERIVED_UNIT(volt_ampere_reactive, s_namedUnit(Units::watt(), UnitSymbol::VoltAmpereReactive))
DEFINE_DERIVED_UNIT(millimetre_of_mercury, HNumber("133.322387415") * Units::pascal())

// CGS units (Source #6). Gauss, maxwell and oersted use the usual SI values.
DEFINE_DERIVED_UNIT(dyne, HNumber("1e-5") * Units::newton())
DEFINE_DERIVED_UNIT(erg, HNumber("1e-7") * Units::joule())
DEFINE_DERIVED_UNIT(barye, HNumber("0.1") * Units::pascal())
DEFINE_DERIVED_UNIT(poise, HNumber("0.1") * Units::pascal() * Units::second())
DEFINE_DERIVED_UNIT(stokes, HNumber("1e-4") * Units::square_metre() / Units::second())
DEFINE_DERIVED_UNIT(galileo, HNumber("0.01") * Units::metre() / (Units::second()*Units::second()))
DEFINE_DERIVED_UNIT(gauss, HNumber("1e-4") * Units::tesla())
DEFINE_DERIVED_UNIT(maxwell, HNumber("1e-8") * Units::weber())
DEFINE_DERIVED_UNIT(oersted, HNumber(1000) / (HNumber(4) * HMath::pi()) * Units::ampere() / Units::metre())

#define SI_PREFIX_CACHE(id, func, name, symbol, exponent) \
    DEFINE_DERIVED_UNIT(func, s_powerOfTen(exponent))
SI_PREFIX_TABLE(SI_PREFIX_CACHE)
#undef SI_PREFIX_CACHE

#define BINARY_PREFIX_CACHE(id, func, name, symbol, exponent) \
    DEFINE_DERIVED_UNIT(func, s_powerOfTwo(exponent))
BINARY_PREFIX_TABLE(BINARY_PREFIX_CACHE)
#undef BINARY_PREFIX_CACHE

#undef SI_PREFIX_TABLE
#undef BINARY_PREFIX_TABLE

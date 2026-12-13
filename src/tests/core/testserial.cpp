// SPDX-FileCopyrightText: 2015-2016, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "math/hmath.h"
#include "math/cmath.h"
#include "core/settings/settings.h"
#include "math/units/units.h"
#include "math/units/unitprovenance.h"
#include "math/quantity.h"
#include "math/algebra/factoredform.h"
#include "tests/testcommon.h"

#include <cstdlib>
#include <string>
#include <iostream>
#include <QJsonDocument>

using namespace std;

typedef Quantity::Format Format;

#define CHECK_SER(x,y) check_ser(__FILE__, __LINE__, #x, x, y)
#define CHECK_DESER_HNUMBER(x,y) check_deser_hnumber(__FILE__, __LINE__, #x, x, y)
#define CHECK_DESER_CNUMBER(x,y) check_deser_cnumber(__FILE__, __LINE__, #x, x, y)
#define CHECK_DESER_QUANTITY(x,y) check_deser_quantity(__FILE__, __LINE__, #x, x, y)
#define CHECK_SER_DESER_HNUMBER(x,y) check_ser_deser_hnumber(__FILE__, __LINE__, #x, x, y)
#define CHECK_SER_DESER_CNUMBER(x,y) check_ser_deser_cnumber(__FILE__, __LINE__, #x, x, y)
#define CHECK_DESER_TYPED(x,y) check_deser_typed(__FILE__, __LINE__, #x, x, y)

static int ser_total_tests = 0;
static int ser_failed_tests = 0;
static int ser_new_failed_tests = 0;

template <class T>
void check_ser(const char* file, int line, const char* msg, const T& num, const char* expected, int issue = 0) {
    /* Serialization */
    QJsonObject obj;
    num.serialize(obj);
    QJsonDocument doc(obj);
    auto array = doc.toJson(QJsonDocument::Compact);
#if QT_VERSION < QT_VERSION_CHECK(5, 3, 0)
    // toJson(Compact) inserts a space after colons in Qt 5.2, see QTBUG-36682.
    array.replace(": ", ":");
#endif
    string result(array.data());
    /* Test result and display info */
    ++ser_total_tests;
    DisplayErrorOnMismatch(file, line, msg, result, expected, ser_failed_tests, ser_new_failed_tests, issue);
}

void check_deser_hnumber(const char* file, int line, const char* msg, const char* str,  const char* expected, int issue = 0) {
    /* Deserialization */
    QJsonDocument doc = QJsonDocument::fromJson(str);
    HNumber num(doc.object());
    /* Test result and display info */
    ++ser_total_tests;
    string result = HMath::format(num, Format::Fixed()).toStdString();
    DisplayErrorOnMismatch(file, line, msg, result, expected, ser_failed_tests, ser_new_failed_tests, issue);
}

void check_deser_cnumber(const char* file, int line, const char* msg, const char* str,  const char* expected, int issue = 0) {
    /* Deserialization */
    QJsonDocument doc = QJsonDocument::fromJson(str);
    CNumber num(doc.object());
    /* Test result and display info */
    ++ser_total_tests;
    string result = CMath::format(num, Format::Fixed()).toStdString();
    DisplayErrorOnMismatch(file, line, msg, result, expected, ser_failed_tests, ser_new_failed_tests, issue);
}

void check_deser_quantity(const char* file, int line, const char* msg, const char* str,  const char* expected, int issue = 0) {
    /* Deserialization */
    QJsonDocument doc = QJsonDocument::fromJson(str);
    Quantity q(doc.object());
    /* Test result and display info */
    ++ser_total_tests;
    string result = DMath::format(q, Format::Fixed()).toStdString();
    DisplayErrorOnMismatch(file, line, msg, result, expected, ser_failed_tests, ser_new_failed_tests, issue);
}

void check_ser_deser_hnumber(const char* file, int line, const char* msg, const HNumber& src, const char* expected, int issue = 0) {
    /* Serialization + deserialization */
    QJsonObject obj;
    src.serialize(obj);
    HNumber dest = HNumber::deSerialize(obj);
    /* Test result and display info */
    string result = HMath::format(dest, Format::General() + Format::Precision(50)).toStdString();
    ++ser_total_tests;
    DisplayErrorOnMismatch(file, line, msg, result, expected, ser_failed_tests, ser_new_failed_tests, issue);
}

void check_ser_deser_cnumber(const char* file, int line, const char* msg, const CNumber& src, const char* expected, int issue = 0) {
    /* Serialization + deserialization */
    QJsonObject obj;
    src.serialize(obj);
    CNumber dest = CNumber::deSerialize(obj);
    /* Test result and display info */
    string result = CMath::format(dest, Format::General() + Format::Precision(50)).toStdString();
    DisplayErrorOnMismatch(file, line, msg, result, expected, ser_failed_tests, ser_new_failed_tests, issue);
}

// The typed unit and unit origin of a saved quantity, and the quantity
// itself, which must stay valid whatever happens to its typed unit.
string typedSummary(const Quantity& q)
{
    string state;
    switch (q.typedUnitState()) {
    case TypedUnitState::Absent: state = "absent"; break;
    case TypedUnitState::Present: state = "present"; break;
    case TypedUnitState::Discarded: state = "discarded"; break;
    case TypedUnitState::Unsupported: state = "unsupported"; break;
    }
    string origin;
    switch (q.unitOrigin()) {
    case UnitOrigin::None: origin = "none"; break;
    case UnitOrigin::Unknown: origin = "unknown"; break;
    case UnitOrigin::Derived: origin = "derived"; break;
    case UnitOrigin::Typed: origin = "typed"; break;
    case UnitOrigin::Semantic: origin = "semantic"; break;
    case UnitOrigin::Explicit: origin = "explicit"; break;
    case UnitOrigin::Legacy: origin = "legacy"; break;
    }
    const string text = q.typedUnit() ? TypedUnits::text(q.typedUnit()->factors()).toStdString() : "";
    return state + " [" + text + "] " + origin + (q.isUnitExplicit() ? " explicit " : " ")
        + DMath::format(q, Format::Fixed()).toStdString();
}

void check_deser_typed(const char* file, int line, const char* msg, const char* str, const char* expected, int issue = 0)
{
    QJsonDocument doc = QJsonDocument::fromJson(str);
    const Quantity q(doc.object());
    ++ser_total_tests;
    DisplayErrorOnMismatch(file, line, msg, typedSummary(q), expected, ser_failed_tests, ser_new_failed_tests, issue);
}

// Every digit of a saved quantity's value reads back unchanged. The result
// tells if val_digits was needed and what the value then shows.
#define CHECK_ROUND_TRIP_QUANTITY(x,y) check_round_trip_quantity(__FILE__, __LINE__, #x, x, y)
void check_round_trip_quantity(const char* file, int line, const char* msg, const Quantity& src,
                               const char* expected, int issue = 0)
{
    QJsonObject obj;
    src.serialize(obj);
    const Quantity dest = Quantity::deSerialize(QJsonDocument(obj).object());
    const CNumber before = src.numericValue();
    const CNumber after = dest.numericValue();
    const bool same = HMath::formatAllDigits(before.real) == HMath::formatAllDigits(after.real)
        && HMath::formatAllDigits(before.imag) == HMath::formatAllDigits(after.imag);
    // Format first: the order of the operands of + below is not fixed.
    bool approximate = false;
    const string text = DMath::format(dest, Format::General(), &approximate).toStdString();
    const string result = string(same ? "same" : "changed")
        + (obj.contains(QLatin1String("val_digits")) ? " digits " : " val ")
        + text + (approximate ? " ~" : " =");
    ++ser_total_tests;
    DisplayErrorOnMismatch(file, line, msg, result, expected, ser_failed_tests, ser_new_failed_tests, issue);
}

int main(int, char**)
{
    // The display strings below describe SI results.
    setRuntimeResultUnits(Settings::ResultUnitsSi);
    /* Serialization tests */
    CHECK_SER(HNumber("3"), "{\"value\":\"3.000000000000000000000000000000000000000000000000000000000000000000000000000000\"}");

    CHECK_SER(CNumber("3"), "{\"value\":\"3.000000000000000000000000000000000000000000000000000000000000000000000000000000\"}");
    CHECK_SER(CNumber("3+1j"), "{\"value\":\"3.000000000000000000000000000000000000000000000000000000000000000000000000000000+1.000000000000000000000000000000000000000000000000000000000000000000000000000000j\"}");

    Quantity a(CNumber("3"));
    a.setFormat(Format::Binary() + Format::Fixed());
    a *= Units::metre();
    a.setDisplayUnit(CNumber("0.3"), QString("foot"));
    const char q_json_blob[] = "{\"dim\":{\"length\":\"1\"},\"format\":{\"base\":\"Binary\",\"mode\":\"Fixed\"},\"unit\":{\"value\":\"0.300000000000000000000000000000000000000000000000000000000000000000000000000000\"},\"unit_explicit\":false,\"unit_name\":\"foot\",\"unit_origin\":\"derived\",\"val\":\"3.000000000000000000000000000000000000000000000000000000000000000000000000000000\"}";
    CHECK_SER(a, q_json_blob);

    // The mark of an explicit target (->) is saved. A quantity saved before
    // the mark existed shows its stored unit as stored.
    Quantity power = Quantity(CNumber("2000")) * Units::watt();
    const char power_json_blob[] = "{\"dim\":{\"length\":\"2\",\"mass\":\"1\",\"time\":\"-3\"},\"unit\":{\"value\":\"1.000000000000000000000000000000000000000000000000000000000000000000000000000000\"},\"unit_explicit\":false,\"unit_name\":\"watt\",\"unit_origin\":\"semantic\",\"val\":\"2000.000000000000000000000000000000000000000000000000000000000000000000000000000000\"}";
    CHECK_SER(power, power_json_blob);
    power.markUnitExplicit();
    const char power_json_blob_explicit[] = "{\"dim\":{\"length\":\"2\",\"mass\":\"1\",\"time\":\"-3\"},\"unit\":{\"value\":\"1.000000000000000000000000000000000000000000000000000000000000000000000000000000\"},\"unit_explicit\":true,\"unit_name\":\"watt\",\"unit_origin\":\"explicit\",\"val\":\"2000.000000000000000000000000000000000000000000000000000000000000000000000000000000\"}";
    CHECK_SER(power, power_json_blob_explicit);
    const char power_json_blob_legacy[] = "{\"dim\":{\"length\":\"2\",\"mass\":\"1\",\"time\":\"-3\"},\"unit\":{\"value\":\"1.000000000000000000000000000000000000000000000000000000000000000000000000000000\"},\"unit_name\":\"watt\",\"val\":\"2000.000000000000000000000000000000000000000000000000000000000000000000000000000000\"}";

    Quantity b(CNumber("1+1j"));
    b.setFormat(Format::Cartesian());
    const char q_json_blob_rect[] = "{\"format\":{\"form\":\"r\"},\"val\":\"1.000000000000000000000000000000000000000000000000000000000000000000000000000000+1.000000000000000000000000000000000000000000000000000000000000000000000000000000j\"}";
    CHECK_SER(b, q_json_blob_rect);
    b.setFormat(Format::Polar());
    const char q_json_blob2[] = "{\"format\":{\"form\":\"e\"},\"val\":\"1.000000000000000000000000000000000000000000000000000000000000000000000000000000+1.000000000000000000000000000000000000000000000000000000000000000000000000000000j\"}";
    CHECK_SER(b, q_json_blob2);
    b.setFormat(Format::Trigonometric());
    const char q_json_blob3[] = "{\"format\":{\"form\":\"t\"},\"val\":\"1.000000000000000000000000000000000000000000000000000000000000000000000000000000+1.000000000000000000000000000000000000000000000000000000000000000000000000000000j\"}";
    CHECK_SER(b, q_json_blob3);
    b.setFormat(Format::Cis());
    const char q_json_blob4[] = "{\"format\":{\"form\":\"c\"},\"val\":\"1.000000000000000000000000000000000000000000000000000000000000000000000000000000+1.000000000000000000000000000000000000000000000000000000000000000000000000000000j\"}";
    CHECK_SER(b, q_json_blob4);
    b.setFormat(Format::PolarAngle());
    const char q_json_blob_phasor[] = "{\"format\":{\"form\":\"p\"},\"val\":\"1.000000000000000000000000000000000000000000000000000000000000000000000000000000+1.000000000000000000000000000000000000000000000000000000000000000000000000000000j\"}";
    CHECK_SER(b, q_json_blob_phasor);

    /* HNumber deserialization tests */
    CHECK_DESER_HNUMBER("{\"format\": \"g\",\"value\": \"1\"}", "1");
    CHECK_DESER_HNUMBER("{\"format\": \"g\",""\"value\": \"0.1\"}", "0.1");
    /* CNumber deserialization tests */
    CHECK_DESER_CNUMBER("{\"format\": \"g\",\"value\": \"1\"}", "1");
    CHECK_DESER_CNUMBER("{\"format\": \"g\",\"value\": \"0.1\"}", "0.1");
    CHECK_DESER_CNUMBER("{\"format\": \"g\",\"value\": \"0.0+1.0j\"}", "1j");
    /* Quantity deserialization tests */
    CHECK_DESER_QUANTITY(q_json_blob, "0b1010 foot");
    CHECK_DESER_QUANTITY(power_json_blob, "2 kW");
    CHECK_DESER_QUANTITY(power_json_blob_explicit, "2000 watt");
    CHECK_DESER_QUANTITY(power_json_blob_legacy, "2000 watt");
    CHECK_DESER_QUANTITY(q_json_blob_rect, "1+1j");
    CHECK_DESER_QUANTITY(q_json_blob2, "1.4142135623730950488 · exp(j · pi / 4)");
    CHECK_DESER_QUANTITY(q_json_blob3, "1.4142135623730950488 · (cos(pi / 4) + j · sin(pi / 4))");
    CHECK_DESER_QUANTITY(q_json_blob4, "1.4142135623730950488 · cis(pi / 4)");
    CHECK_DESER_QUANTITY(q_json_blob_phasor, "1.4142135623730950488 ∠ (pi / 4)");

    /* Unit origin: unit_origin wins over unit_explicit; without either, the
       stored unit is shown as stored and no other origin is guessed. */
#define WATT_JSON(extra) "{\"dim\":{\"length\":\"2\",\"mass\":\"1\",\"time\":\"-3\"},\"unit\":{\"value\":\"1\"},\"unit_name\":\"watt\",\"val\":\"2000\"" extra "}"
    CHECK_DESER_TYPED(WATT_JSON(",\"unit_origin\":\"typed\",\"unit_explicit\":true"), "absent [] typed 2 kW");
    CHECK_DESER_TYPED(WATT_JSON(",\"unit_origin\":\"explicit\",\"unit_explicit\":false"), "absent [] explicit explicit 2000 watt");
    CHECK_DESER_TYPED(WATT_JSON(",\"unit_origin\":\"bogus\",\"unit_explicit\":true"), "absent [] explicit explicit 2000 watt");
    CHECK_DESER_TYPED(WATT_JSON(",\"unit_explicit\":false"), "absent [] unknown 2 kW");
    CHECK_DESER_TYPED(WATT_JSON(""), "absent [] legacy explicit 2000 watt");
    CHECK_DESER_TYPED(WATT_JSON(",\"unit_origin\":\"semantic\""), "absent [] semantic 2 kW");
#undef WATT_JSON

    /* Typed units: saved with registry names, and checked on load. A typed
       unit that is not valid becomes unsupported; the quantity stays. */
    Quantity typedLength = Quantity(CNumber("3000")) * Units::metre();
    typedLength.setTypedUnit({UnitFactor{UnitId::Metre, PrefixId::Kilo, 1}});
    CHECK_SER(typedLength, "{\"dim\":{\"length\":\"1\"},\"typed_unit\":[{\"exp\":1,\"prefix\":\"kilo\",\"unit\":\"metre\"}],\"val\":\"3000.000000000000000000000000000000000000000000000000000000000000000000000000000000\"}");
    typedLength.setTypedUnitState(TypedUnitState::Discarded);
    CHECK_SER(typedLength, "{\"dim\":{\"length\":\"1\"},\"typed_unit_state\":\"discarded\",\"val\":\"3000.000000000000000000000000000000000000000000000000000000000000000000000000000000\"}");
    typedLength.setTypedUnitState(TypedUnitState::Unsupported);
    CHECK_SER(typedLength, "{\"dim\":{\"length\":\"1\"},\"typed_unit_state\":\"unsupported\",\"val\":\"3000.000000000000000000000000000000000000000000000000000000000000000000000000000000\"}");
#define LENGTH_JSON(typed) "{\"dim\":{\"length\":\"1\"},\"val\":\"3000\"," typed "}"
#define KM(rest) "\"typed_unit\":[{\"unit\":\"metre\",\"prefix\":\"kilo\",\"exp\":1}" rest "]"
    CHECK_DESER_TYPED(LENGTH_JSON(KM("")), "present [km] none 3 km");
    CHECK_DESER_TYPED(LENGTH_JSON("\"typed_unit\":[{\"unit\":\"mile\",\"exp\":1}]"), "present [mi] none 3 km");
    CHECK_DESER_TYPED("{\"dim\":{\"length\":\"1\",\"time\":\"-1\"},\"val\":\"10\",\"typed_unit\":[{\"unit\":\"metre\",\"prefix\":\"kilo\",\"exp\":1},{\"unit\":\"hour\",\"exp\":-1}]}",
                      "present [km·h⁻¹] none 10 metre·second⁻¹");
    CHECK_DESER_TYPED("{\"dim\":{\"mass\":\"1\"},\"val\":\"2\",\"typed_unit\":[{\"unit\":\"kilogram\",\"exp\":1}]}",
                      "present [kg] none 2 kg");
    CHECK_DESER_TYPED(LENGTH_JSON("\"typed_unit\":[{\"unit\":\"furlongish\",\"exp\":1}]"), "unsupported [] none 3 km");
    CHECK_DESER_TYPED(LENGTH_JSON("\"typed_unit\":[{\"unit\":\"meter\",\"exp\":1}]"), "unsupported [] none 3 km");
    CHECK_DESER_TYPED(LENGTH_JSON("\"typed_unit\":[{\"unit\":\"metre\",\"exp\":1.5}]"), "unsupported [] none 3 km");
    CHECK_DESER_TYPED(LENGTH_JSON("\"typed_unit\":[{\"unit\":\"metre\",\"exp\":\"1\"}]"), "unsupported [] none 3 km");
    CHECK_DESER_TYPED(LENGTH_JSON("\"typed_unit\":[{\"unit\":\"metre\",\"exp\":0}]"), "unsupported [] none 3 km");
    CHECK_DESER_TYPED(LENGTH_JSON("\"typed_unit\":[{\"unit\":\"metre\",\"exp\":10}]"), "unsupported [] none 3 km");
    CHECK_DESER_TYPED(LENGTH_JSON("\"typed_unit\":[{\"unit\":\"metre\",\"prefix\":\"k\",\"exp\":1}]"), "unsupported [] none 3 km");
    CHECK_DESER_TYPED(LENGTH_JSON("\"typed_unit\":[{\"unit\":\"second\",\"exp\":1}]"), "unsupported [] none 3 km");
    CHECK_DESER_TYPED(LENGTH_JSON(KM(",{\"unit\":\"hour\",\"prefix\":\"kilo\",\"exp\":0}")), "unsupported [] none 3 km");
    CHECK_DESER_TYPED("{\"dim\":{\"time\":\"1\"},\"val\":\"3600\",\"typed_unit\":[{\"unit\":\"hour\",\"prefix\":\"kilo\",\"exp\":1}]}",
                      "unsupported [] none 3600 second");
    CHECK_DESER_TYPED("{\"val\":\"2\",\"typed_unit\":[{\"unit\":\"radian\",\"exp\":1}]}", "unsupported [] none 2");
    CHECK_DESER_TYPED(LENGTH_JSON("\"typed_unit\":{\"unit\":\"metre\",\"exp\":1}"), "unsupported [] none 3 km");
    CHECK_DESER_TYPED(LENGTH_JSON("\"typed_unit\":[]"), "unsupported [] none 3 km");
    CHECK_DESER_TYPED("{\"dim\":{\"length\":\"5\"},\"val\":\"1\",\"typed_unit\":[{\"unit\":\"metre\",\"exp\":1},{\"unit\":\"mile\",\"exp\":1},{\"unit\":\"foot\",\"exp\":1},{\"unit\":\"inch\",\"exp\":1},{\"unit\":\"yard\",\"exp\":1}]}",
                      "unsupported [] none 1 metre⁵");
    CHECK_DESER_TYPED(LENGTH_JSON("\"typed_unit_state\":\"discarded\""), "discarded [] none 3 km");
    CHECK_DESER_TYPED(LENGTH_JSON("\"typed_unit_state\":\"discarded\"," KM("")), "discarded [] none 3 km");
    CHECK_DESER_TYPED(LENGTH_JSON("\"typed_unit_state\":\"something\""), "unsupported [] none 3 km");
#undef KM
#undef LENGTH_JSON

    /* Serialization + deserialization tests */
    CHECK_SER_DESER_HNUMBER(HNumber("3"), "3.00000000000000000000000000000000000000000000000000");
    CHECK_SER_DESER_CNUMBER(CNumber("3"), "3.00000000000000000000000000000000000000000000000000");
    CHECK_SER_DESER_CNUMBER(CNumber("3+1j"), "3.00000000000000000000000000000000000000000000000000+1.00000000000000000000000000000000000000000000000000j");

    /* All digits of a value: val has a fixed number of decimals, so a value
       that needs more is also saved with val_digits and reads back exactly. */
    CHECK_ROUND_TRIP_QUANTITY(Quantity(CNumber("0")), "same val 0 =");
    CHECK_ROUND_TRIP_QUANTITY(Quantity(CNumber("3")), "same val 3 =");
    CHECK_ROUND_TRIP_QUANTITY(Quantity(CNumber("-2.5")), "same val -2.5 =");
    CHECK_ROUND_TRIP_QUANTITY(Quantity(CNumber("1e-78")), "same val 1e-78 =");
    CHECK_ROUND_TRIP_QUANTITY(Quantity(HNumber("3000") / HNumber("3600")), "same digits 0.83333333333333333333 ~");
    CHECK_ROUND_TRIP_QUANTITY(Quantity(HNumber("-2") / HNumber("3")), "same digits -0.66666666666666666667 ~");
    CHECK_ROUND_TRIP_QUANTITY(Quantity(HNumber("1e100") / HNumber("3")), "same digits 3.33333333333333333333e99 ~");
    CHECK_ROUND_TRIP_QUANTITY(Quantity(CNumber("1.2345e-80")), "same digits 1.2345e-80 =");
    CHECK_ROUND_TRIP_QUANTITY(Quantity(CNumber("-1e-400")), "same digits -1e-400 =");
    CHECK_ROUND_TRIP_QUANTITY(Quantity(CNumber(HNumber("1") / HNumber("3"), HNumber("2") / HNumber("3"))),
                              "same digits 0.33333333333333333333+0.66666666666666666667j ~");
    CHECK_ROUND_TRIP_QUANTITY(Quantity(CNumber(HNumber("2"), HNumber("1e-90"))), "same digits 2 ~");
    CHECK_ROUND_TRIP_QUANTITY(Quantity(CNumber(HNumber("1") / HNumber("7"), HNumber("0"))),
                              "same digits 0.14285714285714285714 ~");
    // A typed unit shows the value exactly again after loading, as 3 km/h.
    {
        Quantity speed = Quantity(CNumber("3000")) * Units::metre() / (Quantity(CNumber("3600")) * Units::second());
        speed.setTypedUnit({UnitFactor{UnitId::Metre, PrefixId::Kilo, 1}, UnitFactor{UnitId::Hour, PrefixId::Unknown, -1}});
        setRuntimeResultUnits(Settings::ResultUnitsTyped);
        CHECK_ROUND_TRIP_QUANTITY(speed, "same digits 3 km·h⁻¹ =");
        setRuntimeResultUnits(Settings::ResultUnitsSi);
    }
    // Files without val_digits read val, and val_digits that is not valid is
    // ignored.
    CHECK_DESER_QUANTITY("{\"val\":\"0.5\"}", "0.5");
    CHECK_DESER_QUANTITY("{\"val\":\"0.5\",\"val_digits\":\"2.5e-1\"}", "0.25");
    CHECK_DESER_QUANTITY("{\"val\":\"0.5\",\"val_digits\":\"x\"}", "0.5");
    CHECK_DESER_QUANTITY("{\"val\":\"0.5\",\"val_digits\":2}", "0.5");
    CHECK_DESER_QUANTITY("{\"val\":\"0.5\",\"val_digits\":\"2.5e-1\",\"val_imag_digits\":\"x\"}", "0.5");
    CHECK_DESER_QUANTITY("{\"val\":\"0.5\",\"val_digits\":\"2.5e-1\",\"val_imag_digits\":\"-1.e0\"}", "0.25-1j");

    // A factorization keeps its factors and their status.
    {
        using F = FactoredForm;
        Quantity factored(HNumber(-24));
        factored.setFactoredForm(std::make_shared<const F>(
            F::Domain::Integer, QStringLiteral("-1"),
            QVector<F::Factor>{{QStringLiteral("2"), 3, F::Status::Prime}, {QStringLiteral("3"), 1, F::Status::Prime}}));
        CHECK_SER(factored, "{\"factored\":{\"domain\":\"integer\",\"factors\":[{\"base\":\"2\",\"exponent\":3,\"status\":\"prime\"},{\"base\":\"3\",\"exponent\":1,\"status\":\"prime\"}],\"unit\":\"-1\"},\"val\":\"-24.000000000000000000000000000000000000000000000000000000000000000000000000000000\"}");
        QJsonObject json;
        factored.serialize(json);
        const Quantity restored = Quantity::deSerialize(json);
        ++ser_total_tests;
        if (!restored.factoredForm() || restored.factoredForm()->expression() != QStringLiteral("-1*2^3*3")) {
            ++ser_failed_tests;
            ++ser_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tfactored form round trip [NEW]" << endl;
        }
        // Damaged factor data is dropped; the value stays.
        json[QStringLiteral("factored")] = QJsonObject{{QStringLiteral("domain"), QStringLiteral("gaussian")}};
        ++ser_total_tests;
        if (Quantity::deSerialize(json).factoredForm()) {
            ++ser_failed_tests;
            ++ser_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tdamaged factored form [NEW]" << endl;
        }
    }


    /* Output test satistics */
    if (!ser_failed_tests)
        return 0;
    cout << ser_total_tests  << " total, "
         << ser_failed_tests << " failed, "
         << ser_new_failed_tests << " new" << endl;
    return ser_new_failed_tests;
}

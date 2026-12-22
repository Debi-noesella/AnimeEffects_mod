#include <QtMath>
#include <cmath>
#include <limits>
#include "qjsonarray.h"
#include "qjsonobject.h"
#include "util/MathUtil.h"
#include "util/CollDetect.h"
#include "core/Constant.h"
#include "core/BoneShape.h"

//-------------------------------------------------------------------------------------------------
namespace {
static const float kRangeMin = 0.1f;
} // namespace

namespace core {

//-------------------------------------------------------------------------------------------------
BoneShape::BendRange::BendRange() {
    angle[0] = -1.0f;
    angle[1] = 1.0f;
}

bool BoneShape::BendRange::isValid() const { return angle[0] >= 0.0f && angle[1] <= 0.0f; }

float BoneShape::BendRange::getWeight(float aBendAngle) const {
    if (!isValid())
        return 1.0f;

    // positive angle
    float posiWeight = 0.0f;
    if (angle[0] > 0.0f) {
        const float posiBend = (aBendAngle >= 0.0f) ? aBendAngle : (aBendAngle + 2 * M_PI);
        posiWeight = 1.0f - posiBend / angle[0];
    }
    // negative angle
    float negaWeight = 0.0f;
    if (angle[1] < 0.0f) {
        const float negaBend = (aBendAngle <= 0.0f) ? aBendAngle : (aBendAngle - 2 * M_PI);
        negaWeight = 1.0f - negaBend / angle[1];
    }

    return std::max(0.001f, std::max(posiWeight, negaWeight));
}

//-------------------------------------------------------------------------------------------------
BoneShape::BoneShape():
    mIsValid(),
    mHasCustomInfluenceRegion(),
    mSegment(),
    mVUnit(),
    mVDirAngle(),
    mLength(),
    mRadius(),
    mBounding(),
    mPolygon(),
    mLocalInfluencePolygon(),
    mRootBendRange(),
    mTailBendRange() {}

void BoneShape::updateValidity() {
    const bool hasValidRange = !mRadius[0].isNull() || !mRadius[1].isNull();
    const bool hasLength = mSegment.dir.length() >= Constant::normalizable();
    mIsValid = hasValidRange && hasLength;
    if (mIsValid) {
        mVUnit = mSegment.dir.normalized();
        mLength = mSegment.dir.length();
        mVDirAngle = util::MathUtil::getAngleRad(mVUnit);
    }
}

void BoneShape::setSegment(const util::Segment2D& aSegment) {
    mSegment = aSegment;
    updateValidity();
    if (mHasCustomInfluenceRegion) {
        updateCustomInfluencePolygon();
    }
}

void BoneShape::setRadius(const QVector2D& aRoot, const QVector2D& aTail) {
    mRadius[0] = aRoot;
    mRadius[1] = aTail;
    updateValidity();
}

void BoneShape::setPolygon(const QPolygonF& aPolygon) {
    mHasCustomInfluenceRegion = false;
    mLocalInfluencePolygon.clear();
    mPolygon = aPolygon;
    mBounding = aPolygon.boundingRect();
}

QPolygonF BoneShape::editableInfluenceRegionLocal() const {
    if (mHasCustomInfluenceRegion) {
        return mLocalInfluencePolygon;
    }

    const float rootX = -std::max(mRadius[0].y(), 0.0f);
    const float tailX = mLength + std::max(mRadius[1].y(), 0.0f);
    const float rootWidth = std::max(mRadius[0].x(), kRangeMin);
    const float tailWidth = std::max(mRadius[1].x(), kRangeMin);

    QPolygonF polygon;
    polygon << QPointF(rootX, -rootWidth) << QPointF(tailX, -tailWidth) << QPointF(tailX, tailWidth)
            << QPointF(rootX, rootWidth);
    return polygon;
}

QPolygonF BoneShape::editableInfluenceRegion() const {
    const QPolygonF local = editableInfluenceRegionLocal();
    const QVector2D hUnit(-mVUnit.y(), mVUnit.x());
    QPolygonF polygon;
    for (const QPointF& point : local) {
        const QVector2D world = mSegment.start + point.x() * mVUnit + point.y() * hUnit;
        polygon.append(world.toPointF());
    }
    return polygon;
}

QVector2D BoneShape::influenceRegionPointToLocal(const QVector2D& aPoint) const {
    const QVector2D hUnit(-mVUnit.y(), mVUnit.x());
    const QVector2D relative = aPoint - mSegment.start;
    return QVector2D(QVector2D::dotProduct(relative, mVUnit), QVector2D::dotProduct(relative, hUnit));
}

bool BoneShape::setCustomInfluenceRegion(const QPolygonF& aLocalPolygon) {
    if (!mIsValid || !isValidInfluenceRegion(aLocalPolygon)) {
        return false;
    }

    mHasCustomInfluenceRegion = true;
    mLocalInfluencePolygon = aLocalPolygon;
    updateCustomInfluencePolygon();
    return true;
}

void BoneShape::setAutomaticInfluenceRegion() {
    mHasCustomInfluenceRegion = false;
    mLocalInfluencePolygon.clear();
    mPolygon.clear();
    mBounding = QRectF();
}

bool BoneShape::isValidInfluenceRegion(const QPolygonF& aPolygon) const {
    if (aPolygon.count() != 4) {
        return false;
    }

    float orientation = 0.0f;
    for (int i = 0; i < aPolygon.count(); ++i) {
        const QPointF a = aPolygon[i];
        const QPointF b = aPolygon[(i + 1) % aPolygon.count()];
        const QPointF c = aPolygon[(i + 2) % aPolygon.count()];
        if (!std::isfinite(a.x()) || !std::isfinite(a.y())) {
            return false;
        }
        const float cross = (b.x() - a.x()) * (c.y() - b.y()) - (b.y() - a.y()) * (c.x() - b.x());
        if (!std::isfinite(cross) || std::abs(cross) < 0.001f) {
            return false;
        }
        if (orientation == 0.0f) {
            orientation = cross;
        } else if (orientation * cross < 0.0f) {
            return false;
        }
    }

    return true;
}

void BoneShape::updateCustomInfluencePolygon() {
    if (!mHasCustomInfluenceRegion || !mIsValid) {
        return;
    }

    const QVector2D hUnit(-mVUnit.y(), mVUnit.x());
    mPolygon.clear();
    for (const QPointF& point : mLocalInfluencePolygon) {
        const QVector2D world = mSegment.start + point.x() * mVUnit + point.y() * hUnit;
        mPolygon.append(world.toPointF());
    }
    mBounding = mPolygon.boundingRect();
}

void BoneShape::setBendRange(const BendRange& aRoot, const BendRange& aTail) {
    mRootBendRange = aRoot;
    mTailBendRange = aTail;
}

void BoneShape::setRootBendFromDirections(const QVector2D& aMyDir, const QVector2D& aParentDir) {
    mRootBendRange = BendRange();

    if (!aMyDir.isNull() && !aParentDir.isNull()) {
        auto diff = util::MathUtil::getAngleDifferenceRad(aMyDir, -aParentDir);
        if (diff >= 0.0f) {
            mRootBendRange.angle[0] = diff;
            mRootBendRange.angle[1] = diff - 2 * M_PI;
        } else {
            mRootBendRange.angle[1] = diff;
            mRootBendRange.angle[0] = diff + 2 * M_PI;
        }
    }
}

void BoneShape::adjustTailBendFromDirections(const QVector2D& aMyDir, const QVector2D& aChildDir) {
    if (!aMyDir.isNull() && !aChildDir.isNull()) {
        auto diff = util::MathUtil::getAngleDifferenceRad(-aMyDir, aChildDir);

        float angle[2] = {};
        if (diff >= 0.0f) {
            angle[0] = diff;
            angle[1] = diff - 2 * M_PI;
        } else {
            angle[1] = diff;
            angle[0] = diff + 2 * M_PI;
        }

        if (!mTailBendRange.isValid()) {
            mTailBendRange.angle[0] = angle[0];
            mTailBendRange.angle[1] = angle[1];
        } else {
            // reduce bend range
            mTailBendRange.angle[0] = std::min(mTailBendRange.angle[0], angle[0]);
            mTailBendRange.angle[1] = std::max(mTailBendRange.angle[1], angle[1]);
        }
    }
}

float BoneShape::influence(const QVector2D& aPos) const {
    if (mIsValid) {
        const QPointF pos = aPos.toPointF();
        if (mBounding.contains(pos)) {
            if (mPolygon.containsPoint(pos, Qt::OddEvenFill)) {
                const float weight = getBoneWeight(aPos);
                return mHasCustomInfluenceRegion ? weight * getInfluenceFalloff(aPos) : weight;
            }
        }
    }
    return 0.0f;
}

float BoneShape::getInfluenceFalloff(const QVector2D& aPoint) const {
    float minDistanceSquared = std::numeric_limits<float>::max();
    for (int i = 0; i < mPolygon.count(); ++i) {
        const QVector2D from(mPolygon[i]);
        const QVector2D to(mPolygon[(i + 1) % mPolygon.count()]);
        const QVector2D edge = to - from;
        const float edgeLengthSquared = edge.lengthSquared();
        const float rate = edgeLengthSquared > 0.0f
            ? std::max(0.0f, std::min(1.0f, QVector2D::dotProduct(aPoint - from, edge) / edgeLengthSquared))
            : 0.0f;
        minDistanceSquared = std::min(minDistanceSquared, (aPoint - (from + rate * edge)).lengthSquared());
    }

    const float radius = std::max(kRangeMin, std::min(mRadius[0].x(), mRadius[1].x()));
    const float falloffWidth = 0.25f * radius;
    const float rate = std::max(0.0f, std::min(1.0f, (float)qSqrt(minDistanceSquared) / falloffWidth));
    return rate * rate * (3.0f - 2.0f * rate);
}

float BoneShape::getBoneEllipseWeight(
    const QVector2D& aCenter, const QVector2D& aVUnit, const QVector2D& aRadius, const QVector2D& aPoint
) const {
    if (aRadius.x() >= kRangeMin && aRadius.y() >= kRangeMin) {
#if 1
        const QVector2D dir = aPoint - aCenter;
        const QVector2D vDir = aVUnit * QVector2D::dotProduct(aVUnit, dir);
        const QVector2D hDir = dir - vDir;

        const float radius = aRadius.x();
        const float vScale = radius / aRadius.y();
        const QVector2D skewDir = hDir + vDir * vScale;
        const float skewSqlen = skewDir.lengthSquared();

        if (skewSqlen < radius * radius) {
            return 1.0f - qSqrt(skewSqlen) / radius;
        }
#else
        const QVector2D dir = aPoint - aCenter;
        const QVector2D vDir = aVUnit * QVector2D::dotProduct(aVUnit, dir);
        const QVector2D hDir = dir - vDir;

        const float radius = aRadius.x();
        const float vScale = radius / aRadius.y();
        const QVector2D skewDir = hDir + vDir * vScale;
        const float skewSqlen = skewDir.lengthSquared();

        if (skewSqlen < radius * radius) {
            const float hWeight = 1.0f - hDir.length() / aRadius.x();
            const float vWeight = 1.0f - vDir.length() / aRadius.y();
            return hWeight * vWeight;
        }

#endif
    }
    return 0.0f;
}

#if 0
float BoneShape::getBoneWeight(const QVector2D& aPoint) const
{
    const float rawSegRate = util::CollDetect::getRawSegmentRate(mSegment, aPoint);

    if (rawSegRate < 0.0f)
    { // root ellipse
        const QVector2D range = mRadius[0];
        if (range.x() < kRangeMin) return 0.0f;

        return getBoneEllipseWeight(
                    mSegment.start, mVUnit, range, aPoint) * getWeakness(0.0f);
    }
    else if (rawSegRate <= 1.0f)
    { // a point is in a bone segment range
        const QVector2D range =
                mRadius[0] * (1.0f - rawSegRate) + mRadius[1] * rawSegRate;
        if (range.x() < kRangeMin) return 0.0f;

        const QVector2D segPos = mSegment.start + rawSegRate * mSegment.dir;
        const float diffs = (aPoint - segPos).length();

        if (diffs <= range.x())
        {
            return (1.0f - diffs / range.x()) * getWeakness(rawSegRate);
        }
        else
        {
            return 0.0f;
        }
    }
    else
    { // tail ellipse
        const QVector2D range = mRadius[1];
        if (range.x() < kRangeMin) return 0.0f;

        return getBoneEllipseWeight(
                    mSegment.end(), mVUnit, range, aPoint) * getWeakness(1.0f);
    }
}
#else

float BoneShape::getBoneWeight(const QVector2D& aPoint) const {
    // static const float kWing = (float)(M_PI * 0.25);
    // static const float kWingInv = (float)(M_PI * 0.75);
    // static const float kWing = (float)(M_PI * 0.0);
    // static const float kWingInv = (float)(M_PI * 1.0);

    float twistWeight = 1.0f;

    #if 1
    // root
    const QVector2D start2point = aPoint - mSegment.start;
    if (!start2point.isNull()) {
        const float angle = util::MathUtil::getAngleRad(start2point);
        const float diff = util::MathUtil::getAngleDifferenceRad(mVDirAngle, angle);
        // const float outress = 1.0f - std::max(std::abs(diff) - kWing, 0.0f) / kWingInv;
        // twistWeight *= outress * outress;
        const float outress = mRootBendRange.getWeight(diff);
        twistWeight *= outress * outress;
    }

    const QVector2D end2point = aPoint - mSegment.end();
    if (!end2point.isNull()) {
        const float angle = util::MathUtil::getAngleRad(end2point);
        const float diff = util::MathUtil::getAngleDifferenceRad(mVDirAngle + M_PI, angle);
        // const float outress = 1.0f - std::max(std::abs(diff) - kWing, 0.0f) / kWingInv;
        // twistWeight *= outress * outress;
        const float outress = mTailBendRange.getWeight(diff);
        twistWeight *= outress * outress;
    }
    #endif

    const float rawSegRate = util::CollDetect::getRawSegmentRate(mSegment, aPoint);
    float nearness = 1.0f;

    if (rawSegRate < 0.0f) { // root ellipse
        const QVector2D range = mRadius[0];
        if (range.x() >= kRangeMin) {
            nearness = getBoneEllipseWeight(mSegment.start, mVUnit, range, aPoint);
        }
    } else if (rawSegRate <= 1.0f) { // a point is in a bone segment range
        QVector2D range = mRadius[0] * (1.0f - rawSegRate) + mRadius[1] * rawSegRate;

        if (range.x() >= kRangeMin) {
            const QVector2D segPos = mSegment.start + rawSegRate * mSegment.dir;
            const float diffs = (aPoint - segPos).length();
            nearness = std::max(1.0f - diffs / range.x(), 0.0f);
        }
    } else { // tail ellipse
        const QVector2D range = mRadius[1];

        if (range.x() >= kRangeMin) {
            nearness = getBoneEllipseWeight(mSegment.end(), mVUnit, range, aPoint);
        }
    }

    // return std::min(twistWeight, nearness);
    // return twistWeight * nearness;
    const float ratio = 0.3f * nearness * nearness;
    twistWeight = ratio + (1.0f - ratio) * twistWeight;
    return twistWeight * nearness;
}
#endif


float BoneShape::getWeakness(float aRate) const {
    const float rootV = mRadius[0].y() / mLength;
    const float tailV = mRadius[1].y() / mLength;
    float weakness = 1.0f;

    if (aRate < rootV) {
        weakness *= 0.5f + 0.5f * (1.0f - (rootV - aRate) / rootV);
    }

    if (aRate > 1.0f - tailV) {
        weakness *= 0.5f + 0.5f * (1.0f - (aRate - (1.0f - tailV)) / tailV);
    }

    return weakness;
}

bool BoneShape::serialize(Serializer& aOut) const {
    aOut.write(mIsValid);
    aOut.write(mSegment);
    aOut.write(mVUnit);
    aOut.write(mVDirAngle);
    aOut.write(mLength);
    aOut.write(mRadius[0]);
    aOut.write(mRadius[1]);
    aOut.write(mRootBendRange.angle[0]);
    aOut.write(mRootBendRange.angle[1]);
    aOut.write(mTailBendRange.angle[0]);
    aOut.write(mTailBendRange.angle[1]);
    aOut.write(mBounding);
    aOut.write(mPolygon);
    aOut.write(mHasCustomInfluenceRegion);
    aOut.write(mLocalInfluencePolygon);

    return aOut.checkStream();
}

void addVecToJson(QVector2D vector, QJsonObject* json, QString varName) {
    json->insert(varName + "X", vector.x());
    json->insert(varName + "Y", vector.y());
}

void addRectToJson(QRectF rect, QJsonObject* json, QString varName) {
    json->insert(varName + "Left", rect.left());
    json->insert(varName + "Top", rect.top());
    json->insert(varName + "Width", rect.width());
    json->insert(varName + "Height", rect.height());
}

void addPolyToJson(QPolygonF poly, QJsonObject* json, QString varName) {
    QJsonObject polyObj;
    QJsonArray polys;
    polyObj["PolyCount"] = poly.count();
    int vtxCount = 0;
    while (vtxCount != poly.count()) {
        for (auto vtx : poly) {
            QJsonObject vertex;
            vertex["X"] = vtx.x();
            vertex["Y"] = vtx.y();
            polys.append(vertex);
            vtxCount++;
        }
    }
    polyObj["Vertices"] = polys;
    json->insert(varName, polyObj);
}

QVector2D objToVect(QJsonObject obj, QString varName) {
    return QVector2D(obj[varName + "X"].toDouble(), obj[varName + "Y"].toDouble());
}

QRectF objToRect(QJsonObject obj, QString varName) {
    return QRectF(
        obj[varName + "Left"].toDouble(),
        obj[varName + "Top"].toDouble(),
        obj[varName + "Width"].toDouble(),
        obj[varName + "Height"].toDouble()
    );
}

QPolygonF objToPoly(QJsonObject obj, QString varName) {
    QJsonObject polyKey = obj[varName].toObject();
    QJsonArray polyArray = polyKey["Vertices"].toArray();
    QPolygonF poly;
    int polyCount = polyKey["PolyCount"].toInt();
    int vtxCount = 0;
    while (vtxCount != polyCount) {
        for (auto vtx : qAsConst(polyArray)) {
            QJsonObject vertex = vtx.toObject();
            poly.append(QPointF(vertex["X"].toDouble(), vertex["Y"].toDouble()));
            vtxCount++;
        }
    }
    return poly;
}

void BoneShape::deserializeFromJson(QJsonObject json) {
    QJsonObject shape = json["Shape"].toObject();
    mIsValid = shape["Valid"].toBool();
    mSegment.start = objToVect(shape, "SegmentStart");
    mSegment.dir = objToVect(shape, "SegmentDir");
    mVUnit = objToVect(shape, "Unit");
    mVDirAngle = shape["DirAngle"].toDouble();
    mLength = shape["Length"].toDouble();
    mRadius[0] = objToVect(shape, "Radius0");
    mRadius[1] = objToVect(shape, "Radius1");
    mRootBendRange.angle[0] = shape["RootBendAngle0"].toDouble();
    mRootBendRange.angle[1] = shape["RootBendAngle1"].toDouble();
    mTailBendRange.angle[0] = shape["TailBendRange0"].toDouble();
    mTailBendRange.angle[1] = shape["TailBendRange1"].toDouble();
    mBounding = objToRect(shape, "Bounding");
    mPolygon = objToPoly(shape, "Polygon");
    mHasCustomInfluenceRegion = shape["CustomInfluence"].toBool(false);
    mLocalInfluencePolygon = objToPoly(shape, "LocalInfluencePolygon");
    if (mHasCustomInfluenceRegion && isValidInfluenceRegion(mLocalInfluencePolygon)) {
        updateCustomInfluencePolygon();
    } else {
        mHasCustomInfluenceRegion = false;
        mLocalInfluencePolygon.clear();
    }
}

QJsonObject BoneShape::serializeToJson() const {
    QJsonObject shape;
    shape["Valid"] = mIsValid;
    addVecToJson(mSegment.start, &shape, "SegmentStart");
    addVecToJson(mSegment.dir, &shape, "SegmentDir");
    addVecToJson(mVUnit, &shape, "Unit");
    shape["DirAngle"] = mVDirAngle;
    shape["Length"] = mLength;
    addVecToJson(mRadius[0], &shape, "Radius0");
    addVecToJson(mRadius[1], &shape, "Radius1");
    shape["RootBendAngle0"] = mRootBendRange.angle[0];
    shape["RootBendAngle1"] = mRootBendRange.angle[1];
    shape["TailBendRange0"] = mTailBendRange.angle[0];
    shape["TailBendRange1"] = mTailBendRange.angle[1];
    addRectToJson(mBounding, &shape, "Bounding");
    addPolyToJson(mPolygon, &shape, "Polygon");
    shape["CustomInfluence"] = mHasCustomInfluenceRegion;
    addPolyToJson(mLocalInfluencePolygon, &shape, "LocalInfluencePolygon");
    return shape;
}

bool BoneShape::deserialize(Deserializer& aIn) {
    aIn.read(mIsValid);
    aIn.read(mSegment);
    aIn.read(mVUnit);
    aIn.read(mVDirAngle);
    aIn.read(mLength);
    aIn.read(mRadius[0]);
    aIn.read(mRadius[1]);
    aIn.read(mRootBendRange.angle[0]);
    aIn.read(mRootBendRange.angle[1]);
    aIn.read(mTailBendRange.angle[0]);
    aIn.read(mTailBendRange.angle[1]);
    aIn.read(mBounding);
    aIn.read(mPolygon);
    mHasCustomInfluenceRegion = false;
    mLocalInfluencePolygon.clear();
    if (aIn.version() >= QVersionNumber(0, 8)) {
        aIn.read(mHasCustomInfluenceRegion);
        aIn.read(mLocalInfluencePolygon);
        if (mHasCustomInfluenceRegion && isValidInfluenceRegion(mLocalInfluencePolygon)) {
            updateCustomInfluencePolygon();
        } else {
            mHasCustomInfluenceRegion = false;
            mLocalInfluencePolygon.clear();
        }
    }

    return aIn.checkStream();
}

} // namespace core

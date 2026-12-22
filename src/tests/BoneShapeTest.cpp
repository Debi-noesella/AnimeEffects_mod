#include <cmath>
#include <array>
#include <iostream>
#include <QJsonObject>
#include "XCAssert.h"
#include "core/BoneShape.h"

XCAssertHandler* gXCAssertHandler = nullptr;

using core::BoneShape;

namespace {
QPolygonF makeRegion() {
    QPolygonF region;
    region << QPointF(-5.0, -20.0) << QPointF(105.0, -20.0) << QPointF(105.0, 20.0) << QPointF(-5.0, 20.0);
    return region;
}

bool near(float aLeft, float aRight, float aTolerance = 0.001f) {
    return std::abs(aLeft - aRight) <= aTolerance;
}
} // namespace

int main() {
    BoneShape shape;
    shape.setSegment(util::Segment2D(QVector2D(0.0f, 0.0f), QVector2D(100.0f, 0.0f)));
    shape.setRadius(QVector2D(20.0f, 5.0f), QVector2D(20.0f, 5.0f));
    if (!shape.setCustomInfluenceRegion(makeRegion())) {
        std::cerr << "A valid quadrilateral was rejected.\n";
        return 1;
    }

    const float centerWeight = shape.influence(QVector2D(50.0f, 0.0f));
    const float edgeWeight = shape.influence(QVector2D(50.0f, 20.0f));
    const float nearEdgeWeight = shape.influence(QVector2D(50.0f, 19.0f));
    if (!near(centerWeight, 1.0f) || !(nearEdgeWeight > edgeWeight && nearEdgeWeight < centerWeight)) {
        std::cerr << "Custom falloff is not smooth from the center to the region edge.\n";
        return 1;
    }

    BoneShape automatic;
    automatic.setSegment(util::Segment2D(QVector2D(0.0f, 0.0f), QVector2D(100.0f, 0.0f)));
    automatic.setRadius(QVector2D(20.0f, 5.0f), QVector2D(20.0f, 5.0f));
    automatic.setPolygon(makeRegion());
    if (!near(automatic.influence(QVector2D(50.0f, 19.0f)), 0.05f)) {
        std::cerr << "The automatic influence calculation changed.\n";
        return 1;
    }

    QPolygonF invalidRegion;
    invalidRegion << QPointF(-5.0, -20.0) << QPointF(105.0, 20.0) << QPointF(105.0, -20.0)
                  << QPointF(-5.0, 20.0);
    if (shape.setCustomInfluenceRegion(invalidRegion) || !shape.hasCustomInfluenceRegion()) {
        std::cerr << "An invalid quadrilateral changed the custom region.\n";
        return 1;
    }

    const QPolygonF savedLocalRegion = shape.editableInfluenceRegionLocal();
    const QJsonObject json = shape.serializeToJson();
    QJsonObject wrapper;
    wrapper["Shape"] = json;
    BoneShape restored;
    restored.deserializeFromJson(wrapper);
    if (!restored.hasCustomInfluenceRegion() || restored.editableInfluenceRegionLocal() != savedLocalRegion) {
        std::cerr << "Custom region did not survive JSON serialization.\n";
        return 1;
    }

    QJsonObject legacyShape = json;
    legacyShape.remove("CustomInfluence");
    legacyShape.remove("LocalInfluencePolygon");
    wrapper["Shape"] = legacyShape;
    BoneShape legacy;
    legacy.deserializeFromJson(wrapper);
    if (legacy.hasCustomInfluenceRegion()) {
        std::cerr << "A legacy shape did not default to automatic influence.\n";
        return 1;
    }

    shape.setSegment(util::Segment2D(QVector2D(10.0f, 20.0f), QVector2D(0.0f, 100.0f)));
    shape.setRadius(QVector2D(20.0f, 5.0f), QVector2D(20.0f, 5.0f));
    if (!near(shape.influence(QVector2D(10.0f, 70.0f)), centerWeight)) {
        std::cerr << "The custom region did not follow its bone-local frame.\n";
        return 1;
    }

    std::array<BoneShape, 3> chain;
    const std::array<QVector2D, 3> starts = {
        QVector2D(0.0f, 0.0f), QVector2D(80.0f, 0.0f), QVector2D(150.71068f, 70.71068f)
    };
    const std::array<QVector2D, 3> directions = {
        QVector2D(100.0f, 0.0f), QVector2D(70.71068f, 70.71068f), QVector2D(0.0f, 100.0f)
    };
    for (int i = 0; i < 3; ++i) {
        chain[i].setSegment(util::Segment2D(starts[i], directions[i]));
        chain[i].setRadius(QVector2D(20.0f, 5.0f), QVector2D(20.0f, 5.0f));
        if (!chain[i].setCustomInfluenceRegion(makeRegion())) {
            std::cerr << "A bent chain region was rejected.\n";
            return 1;
        }
    }

    const QVector2D overlap(80.0f, 0.0f);
    const float firstWeight = chain[0].influence(overlap);
    const float secondWeight = chain[1].influence(overlap);
    const float overlapSum = firstWeight + secondWeight;
    if (firstWeight <= 0.0f || secondWeight <= 0.0f ||
        !near(firstWeight / overlapSum + secondWeight / overlapSum, 1.0f)) {
        std::cerr << "Neighboring bent-chain regions did not overlap with normalizable weights.\n";
        return 1;
    }

    shape.setAutomaticInfluenceRegion();
    if (shape.hasCustomInfluenceRegion()) {
        std::cerr << "Automatic influence mode was not restored.\n";
        return 1;
    }

    return 0;
}

#include <QHeaderView>
#include <QSignalBlocker>
#include "core/TimeCacheAccessor.h"
#include "core/TimeKeyExpans.h"
#include "gui/LayersManagerWidget.h"

namespace gui {

LayersManagerWidget::LayersManagerWidget(QWidget* aParent):
    QTreeWidget(aParent),
    mProject(),
    mTimeLineSlot(),
    mNodeAttributeSlot(),
    mTreeRestructuredSlot(),
    mItems(),
    mSelectedNode() {
    setColumnCount(3);
    setHeaderLabels({tr("Layer"), tr("Default (local)"), tr("Current (world)")});
    setSelectionMode(QAbstractItemView::SingleSelection);
    setSelectionBehavior(QAbstractItemView::SelectRows);
    setUniformRowHeights(true);
    setSortingEnabled(false);
    header()->setSectionResizeMode(0, QHeaderView::Stretch);
    header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);

    connect(this, &QTreeWidget::itemSelectionChanged, this, [this]() {
        core::ObjectNode* node = nodeFromItem(currentItem());
        if (node) {
            onLayerSelected(node);
        }
    });
}

LayersManagerWidget::~LayersManagerWidget() { unlinkProject(); }

void LayersManagerWidget::unlinkProject() {
    if (mProject) {
        mProject->onTimeLineModified.disconnect(mTimeLineSlot);
        mProject->onNodeAttributeModified.disconnect(mNodeAttributeSlot);
        mProject->onTreeRestructured.disconnect(mTreeRestructuredSlot);
        mProject.reset();
    }
}

void LayersManagerWidget::setProject(core::Project* aProject) {
    unlinkProject();
    mItems.clear();
    clear();

    if (aProject) {
        mProject = aProject->pointee();
        mTimeLineSlot = aProject->onTimeLineModified.connect(this, &LayersManagerWidget::onTimeLineModified);
        mNodeAttributeSlot =
            aProject->onNodeAttributeModified.connect(this, &LayersManagerWidget::onNodeAttributeModified);
        mTreeRestructuredSlot =
            aProject->onTreeRestructured.connect(this, &LayersManagerWidget::onTreeRestructured);
    }

    rebuildTree();
}

void LayersManagerWidget::setSelectedNode(core::ObjectNode* aNode) {
    mSelectedNode = aNode;
    const QSignalBlocker blocker(this);
    auto item = mItems.value(aNode, nullptr);
    if (item) {
        for (QTreeWidgetItem* parent = item->parent(); parent; parent = parent->parent()) {
            parent->setExpanded(true);
        }
        setCurrentItem(item);
        item->setSelected(true);
        scrollToItem(item);
    } else {
        clearSelection();
        setCurrentItem(nullptr);
    }
}

void LayersManagerWidget::updateFrame() { updateDepths(); }

void LayersManagerWidget::rebuildTree() {
    mItems.clear();
    clear();

    if (!mProject || !mProject->objectTree().topNode()) {
        return;
    }

    core::ObjectNode* root = mProject->objectTree().topNode();
    for (core::ObjectNode* child : root->children()) {
        appendNode(nullptr, *child);
    }

    setSelectedNode(mSelectedNode);
    updateDepths();
}

void LayersManagerWidget::appendNode(QTreeWidgetItem* aParent, core::ObjectNode& aNode) {
    auto item = aParent ? new QTreeWidgetItem(aParent) : new QTreeWidgetItem(this);
    item->setText(0, aNode.name());
    item->setData(0, Qt::UserRole, QVariant::fromValue<quintptr>(reinterpret_cast<quintptr>(&aNode)));
    item->setFlags(item->flags() | Qt::ItemIsSelectable | Qt::ItemIsEnabled);
    mItems.insert(&aNode, item);

    for (core::ObjectNode* child : aNode.children()) {
        appendNode(item, *child);
    }
}

void LayersManagerWidget::updateDepths() {
    if (!mProject || !mProject->objectTree().topNode()) {
        return;
    }

    core::ObjectNode* root = mProject->objectTree().topNode();
    core::TimeCacheAccessor accessor(
        *root, mProject->objectTree().timeCacheLock(), mProject->currentTimeInfo(), false
    );

    for (auto it = mItems.constBegin(); it != mItems.constEnd(); ++it) {
        core::ObjectNode* node = it.key();
        QTreeWidgetItem* item = it.value();
        if (!node->timeLine()) {
            continue;
        }

        item->setText(1, QString::number(node->initialDepth(), 'f', 3));
        item->setText(2, QString::number(accessor.get(*node).worldDepth(), 'f', 3));
    }
}

core::ObjectNode* LayersManagerWidget::nodeFromItem(const QTreeWidgetItem* aItem) const {
    if (!aItem) {
        return nullptr;
    }
    const quintptr value = aItem->data(0, Qt::UserRole).value<quintptr>();
    return reinterpret_cast<core::ObjectNode*>(value);
}

void LayersManagerWidget::onTimeLineModified(core::TimeLineEvent&, bool) { updateDepths(); }

void LayersManagerWidget::onNodeAttributeModified(core::ObjectNode&, bool) { updateDepths(); }

void LayersManagerWidget::onTreeRestructured(core::ObjectTreeEvent&, bool) { rebuildTree(); }

} // namespace gui

#ifndef GUI_LAYERSMANAGERWIDGET_H
#define GUI_LAYERSMANAGERWIDGET_H

#include <QHash>
#include <QTreeWidget>
#include "util/LinkPointer.h"
#include "util/Signaler.h"
#include "util/SlotId.h"
#include "core/Project.h"

namespace gui {

class LayersManagerWidget: public QTreeWidget {
public:
    explicit LayersManagerWidget(QWidget* aParent);
    ~LayersManagerWidget();

    void setProject(core::Project* aProject);
    void setSelectedNode(core::ObjectNode* aNode);
    void updateFrame();

    util::Signaler<void(core::ObjectNode*)> onLayerSelected;

private:
    void unlinkProject();
    void rebuildTree();
    void appendNode(QTreeWidgetItem* aParent, core::ObjectNode& aNode);
    void updateDepths();
    core::ObjectNode* nodeFromItem(const QTreeWidgetItem* aItem) const;
    void onTimeLineModified(core::TimeLineEvent& aEvent, bool aUndo);
    void onNodeAttributeModified(core::ObjectNode& aNode, bool aUndo);
    void onTreeRestructured(core::ObjectTreeEvent& aEvent, bool aUndo);

    util::LinkPointer<core::Project> mProject;
    util::SlotId mTimeLineSlot;
    util::SlotId mNodeAttributeSlot;
    util::SlotId mTreeRestructuredSlot;
    QHash<core::ObjectNode*, QTreeWidgetItem*> mItems;
    core::ObjectNode* mSelectedNode;
};

} // namespace gui

#endif // GUI_LAYERSMANAGERWIDGET_H

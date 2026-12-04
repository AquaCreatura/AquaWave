#include "AquaSchemeWindow.h"

#include "AquaSchemeDrawer.h"
#include "SchemePalette.h"

namespace scheme
{
	AquaSchemeWindow::AquaSchemeWindow(QWidget* parent)
		: QDialog(parent)
	{
		ui_.setupUi(this);

		drawer_ = new AquaSchemeDrawer(ui_.canvas);
		ui_.canvas_layout->addWidget(drawer_);

		connect(drawer_, &AquaSchemeDrawer::NodeDropRequested,
			this, &AquaSchemeWindow::NodeDropRequested);
		connect(drawer_, &AquaSchemeDrawer::NodeDeleteRequested,
			this, &AquaSchemeWindow::NodeDeleteRequested);
		connect(drawer_, &AquaSchemeDrawer::NodeDoubleClicked,
			this, &AquaSchemeWindow::NodeDoubleClicked);
		connect(drawer_, &AquaSchemeDrawer::LinkCreateRequested,
			this, &AquaSchemeWindow::LinkCreateRequested);
		connect(drawer_, &AquaSchemeDrawer::GraphChanged,
			this, &AquaSchemeWindow::GraphChanged);
		connect(ui_.palette, &SchemePalette::NodeRequested,
			this, [this](int ark_type) {
				emit NodeDropRequested(ark_type, drawer_->SuggestPosition());
			});
	}

	AquaSchemeWindow::~AquaSchemeWindow() = default;

	void AquaSchemeWindow::SetGraph(SchemeGraph* graph)
	{
		drawer_->SetGraph(graph);
	}

	void AquaSchemeWindow::Refresh()
	{
		drawer_->Refresh();
	}
}

#include "AquaSchemeWindow.h"

#include "SchemeScene.h"
#include "SchemeView.h"
#include "SchemeNodeItem.h"
#include "Utilities/ThemeManager.h"

#include "Database/AquaDatabase.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qobject.h>
#include <QtCore/qsize.h>
#include <QtGui/qevent.h>
#include <QtGui/qicon.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qscrollbar.h>
#include <QtWidgets/qfiledialog.h>
#include <QPointer>

namespace scheme
{
	AquaSchemeWindow::AquaSchemeWindow(QWidget* parent)
		: QDialog(parent)
	{
		ui_.setupUi(this);

		// Left-panel action buttons: themed icon glyph with a text label beside
		// it (floppy / plus / magnifier). AutoSave checkbox stays text-only.
		ui_.save_button->setText(tr("Save"));
		ui_.new_button->setText(tr("New"));
		ui_.choose_button->setText(tr("Choose"));
		ui_.save_button->setToolTip(tr("Save"));
		ui_.new_button->setToolTip(tr("New"));
		ui_.choose_button->setToolTip(tr("Choose"));
		ui_.save_button->setIconSize(QSize(20, 20));
		ui_.new_button->setIconSize(QSize(20, 20));
		ui_.choose_button->setIconSize(QSize(20, 20));
		ApplyButtonIcons();

		QPointer<AquaSchemeWindow> self(this);
		aqua::ThemeManager::instance().addListener(this, [self](aqua::Theme) {
			if (self)
				self->ApplyButtonIcons();
		});

		scene_ = new SchemeScene(this);
		view_ = new SchemeView(ui_.canvas);
		view_->SetScene(scene_);
		ui_.canvas_layout->addWidget(view_);

		connect(scene_, &SchemeScene::NodeDropRequested,
			this, &AquaSchemeWindow::NodeDropRequested);
		connect(scene_, &SchemeScene::NodeDeleteRequested,
			this, &AquaSchemeWindow::NodeDeleteRequested);
		connect(scene_, &SchemeScene::NodeDoubleClicked,
			this, &AquaSchemeWindow::NodeDoubleClicked);
		connect(scene_, &SchemeScene::LinkCreateRequested,
			this, &AquaSchemeWindow::LinkCreateRequested);
		connect(scene_, &SchemeScene::LinkDeleteRequested,
			this, &AquaSchemeWindow::LinkDeleteRequested);
		connect(scene_, &SchemeScene::GraphChanged,
			this, &AquaSchemeWindow::GraphChanged);

		connect(ui_.palette, &SchemePalette::NodeRequested,
			this, [this](int ark_type) {
				emit NodeDropRequested(ark_type, scene_->SuggestPosition());
			});

		connect(ui_.save_button, &QPushButton::clicked,
			this, &AquaSchemeWindow::SaveRequested);
		connect(ui_.new_button, &QPushButton::clicked,
			this, &AquaSchemeWindow::NewRequested);
		connect(ui_.choose_button, &QPushButton::clicked,
			this, &AquaSchemeWindow::ChooseRequested);
		connect(ui_.autosave_check, &QCheckBox::toggled,
			this, &AquaSchemeWindow::AutoSaveChanged);

		SetSchemePath(QString());
	}

	AquaSchemeWindow::~AquaSchemeWindow() = default;

	void AquaSchemeWindow::SetGraph(SchemeGraph* graph)
	{
		scene_->SetGraph(graph);
	}

	void AquaSchemeWindow::Refresh()
	{
		scene_->Rebuild();
	}

	void AquaSchemeWindow::SetAutoSave(bool enabled)
	{
		QSignalBlocker blocker(ui_.autosave_check);
		ui_.autosave_check->setChecked(enabled);
	}

	void AquaSchemeWindow::SetSchemePath(const QString& path)
	{
		if (path.isEmpty())
		{
			ui_.file_label->setText(tr("New scheme\n(unsaved)"));
			ui_.file_label->setToolTip(QString());
		}
		else
		{
			ui_.file_label->setText(QFileInfo(path).fileName());
			ui_.file_label->setToolTip(path);
		}
	}

	void AquaSchemeWindow::ResetViewOrigin()
	{
		if (view_)
		{
			view_->resetTransform();
			view_->horizontalScrollBar()->setValue(0);
			view_->verticalScrollBar()->setValue(0);
		}
	}

	QString AquaSchemeWindow::AskSavePath(const QString& suggested)
	{
		return QFileDialog::getSaveFileName(this, tr("Save scheme"),
			suggested, tr("Scheme files (*.json)"));
	}

	QString AquaSchemeWindow::AskOpenPath(const QString& start_dir)
	{
		const QString dir = start_dir.isEmpty()
			? aqua::SchemeDirectory()
			: start_dir;
		return QFileDialog::getOpenFileName(this, tr("Choose scheme"),
			dir, tr("Scheme files (*.json)"));
	}

	void AquaSchemeWindow::showEvent(QShowEvent* event)
	{
		QDialog::showEvent(event);
		if (view_)
			view_->setFocus();
	}

	void AquaSchemeWindow::ApplyButtonIcons()
	{
		const aqua::ThemeManager& theme = aqua::ThemeManager::instance();
		struct Binding { QPushButton* button; const char* base_path; };
		const Binding bindings[] = {
			{ ui_.save_button,   ":/buttons/button_images/save.png" },
			{ ui_.new_button,    ":/buttons/button_images/new.png" },
			{ ui_.choose_button, ":/buttons/button_images/open.png" },
		};
		for (const auto& binding : bindings)
		{
			if (binding.button)
				binding.button->setIcon(theme.themedIconSet(QString::fromLatin1(binding.base_path)));
		}
	}
}


// MainFrm.cpp : implementation of the CMainFrame class
//

#include "pch.h"
#include "framework.h"
#include "EverettGUI.h"

#include "MFCTreeManager.h"

#include "CTrackedDlg.h"

#include "CSaveLoadDlg.h"
#include "CBrowseAndLoadDialog.h"
#include "CPlaceObjectDialog.h"
#include "CLoadingDialog.h"
#include "CObjectEditDialog.h"
#include "CDLLLoaderDlg.h"
#include "CGameProducerDlg.h"

#include "MainFrm.h"
#include "AdString.h"

#include "EverettException.h"
#include "BasicPanic.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

// CMainFrame

constexpr size_t ScriptIconID = ID_BUTTON32775;

IMPLEMENT_DYNAMIC(CMainFrame, CFrameWnd)

BEGIN_MESSAGE_MAP(CMainFrame, CFrameWnd)
	ON_WM_CREATE()
	ON_WM_SETFOCUS()
	ON_WM_TIMER()
	ON_WM_CLOSE()
	ON_COMMAND(ID_LOAD_FILE,   &CMainFrame::OnLoad)
	ON_COMMAND(ID_SAVE_FILE,   &CMainFrame::OnSave)
	ON_COMMAND(ID_APP_ABOUT,   &CMainFrame::OnLoadModel)
	ON_COMMAND(ID_BUTTON32771, &CMainFrame::OnPlaceSolid)
	ON_COMMAND(ID_BUTTON32772, &CMainFrame::OnPlaceLight)
	ON_COMMAND(ID_BUTTON32773, &CMainFrame::OnPlaceSound)
	ON_COMMAND(ID_BUTTON32779, &CMainFrame::OnPlaceCollider)
	ON_COMMAND(ID_BUTTON32774, &CMainFrame::OnCameraOptions)
	ON_COMMAND(ScriptIconID, &CMainFrame::OnScriptOptions)
	ON_COMMAND(ID_BUTTON32778, &CMainFrame::OnGameProduce)
	ON_MESSAGE(ExecuteOnMainThreadID, &CMainFrame::ExecuteOnMainThread)
	ON_NOTIFY(NM_CUSTOMDRAW, AFX_IDW_TOOLBAR, &CMainFrame::OnCustomToolbarDraw)
END_MESSAGE_MAP()

static UINT indicators[] =
{
	ID_SEPARATOR,           // status line indicator
	ID_INDICATOR_CAPS,
	ID_INDICATOR_NUM,
	ID_INDICATOR_SCRL,
};

// CMainFrame construction/destruction

CMainFrame::CMainFrame() noexcept
{
	try
	{
#if _DEBUG
		engine.SetShaderPath("..\\ProjectEverett\\debugShaders");
		engine.SetFontPath("..\\ProjectEverett\\fonts");
		engine.SetModelPath("..\\ProjectEverett\\models");
#endif
		engine.AddWorldLoadCallback([this]() {
			CTrackedDlg::CloseModals(CTrackedDlg::CloseModalCode::Abort) && ClearTree() && LoadObjectNamesToTree() && 
			mainWindow->SetSelectedScriptDLLInfo(engine.GetScriptDllsOnState(EverettStructs::DLLLoadState::Preloaded));
		});

		constexpr float renderWindowWidthRatio = 0.42f;
		constexpr float renderWindowHeightRatio = 0.55f;

		engine.CreateAndSetupMainWindow(
			static_cast<int>(renderWindowWidthRatio * windowWidth), 
			static_cast<int>(renderWindowHeightRatio * windowHeight), 
			"Everett"
		);
		engine.SetMainThreadInfo(windowName, ExecuteOnMainThreadID);
		// Allowing custom icons for games will probably have this removed
		GetActiveWindow()->SetIcon(AfxGetApp()->LoadIconW(IDR_MAINFRAME), false);
		engine.SetDefaultControls();
		engine.EnableGizmoCreation();
	}
	catch (const EverettException&)
	{
		// Inability to create render window is fatal, crash
		std::terminate();
	}
	engineRenderThread = std::thread([this] () { 
		try
		{
			engine.RunRenderWindow();
			engine.CloseWindow(windowName);
		}
		catch (const EverettException&)
		{
			std::terminate();
		}
	});

	NameEditChecker::SetNameCheckFunc([this](const std::string& name) { return engine.GetAvailableObjectName(name); });
}

CMainFrame::~CMainFrame()
{
	engine.RemoveWindowHandler(windowName);
	engine.StopRenderWindow();
	engineRenderThread.join();
}

int CMainFrame::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
	if (CFrameWnd::OnCreate(lpCreateStruct) == -1)
		return -1;

	// create a view to occupy the client area of the frame
	if (!m_wndView.Create(nullptr, nullptr, AFX_WS_DEFAULT_VIEW, CRect(0, 0, 0, 0), this, AFX_IDW_PANE_FIRST, nullptr))
	{
		TRACE0("Failed to create view window\n");
		return -1;
	}

	if (!m_wndToolBar.CreateEx(this, TBSTYLE_FLAT, WS_CHILD | WS_VISIBLE | CBRS_TOP | CBRS_GRIPPER | CBRS_TOOLTIPS | CBRS_FLYBY | CBRS_SIZE_DYNAMIC) ||
		!m_wndToolBar.LoadToolBar(IDR_MAINFRAME))
	{
		TRACE0("Failed to create toolbar\n");
		return -1;      // fail to create
	}

	if (!m_wndStatusBar.Create(this))
	{
		TRACE0("Failed to create status bar\n");
		return -1;      // fail to create
	}
	m_wndStatusBar.SetIndicators(indicators, sizeof(indicators)/sizeof(UINT));

	CCreateContext context;
	context.m_pNewViewClass = RUNTIME_CLASS(CMainWindow);
	context.m_pCurrentDoc = nullptr;

	mainWindow = reinterpret_cast<CMainWindow*>(CreateView(&context));
	mainWindow->SetEverettEngineRef(engine);

	mainWindow->ShowWindow(SW_SHOW);
	
	constexpr float mainWindowWidthRatio = 0.25f;
	constexpr float mainWindowHeightRatio = 0.55f;

	SetWindowPos(
		nullptr, 0, 0, 
		static_cast<int>(mainWindowWidthRatio * windowWidth), static_cast<int>(mainWindowHeightRatio * windowHeight), 0
	);

	SetActiveView(mainWindow);
	BringWindowToTop();
	engine.AddCurrentWindowHandler(windowName);
	RecalcLayout();

	// TODO: Delete these three lines if you don't want the toolbar to be dockable
	m_wndToolBar.EnableDocking(CBRS_ALIGN_ANY);
	EnableDocking(CBRS_ALIGN_ANY);
	DockControlBar(&m_wndToolBar);

	SetIcon(AfxGetApp()->LoadIconW(IDR_MAINFRAME), false);

	return 0;
}

BOOL CMainFrame::PreCreateWindow(CREATESTRUCT& cs)
{
	if( !CFrameWnd::PreCreateWindow(cs) )
		return FALSE;
	// TODO: Modify the Window class or styles here by modifying
	//  the CREATESTRUCT cs

	cs.dwExStyle &= ~WS_EX_CLIENTEDGE;
	cs.lpszClass = AfxRegisterWndClass(0);
	return TRUE;
}

// CMainFrame diagnostics

#ifdef _DEBUG
void CMainFrame::AssertValid() const
{
	CFrameWnd::AssertValid();
}

void CMainFrame::Dump(CDumpContext& dc) const
{
	CFrameWnd::Dump(dc);
}
#endif //_DEBUG


// CMainFrame message handlers

void CMainFrame::OnSetFocus(CWnd* /*pOldWnd*/)
{
	// forward focus to the view window
	m_wndView.SetFocus();
}

BOOL CMainFrame::OnCmdMsg(UINT nID, int nCode, void* pExtra, AFX_CMDHANDLERINFO* pHandlerInfo)
{
	// let the view have first crack at the command
	if (m_wndView.OnCmdMsg(nID, nCode, pExtra, pHandlerInfo))
		return TRUE;

	// otherwise, do default handling
	return CFrameWnd::OnCmdMsg(nID, nCode, pExtra, pHandlerInfo);
}

bool CMainFrame::ClearTree()
{
	mainWindow->GetObjectTree().ClearNonRootNodes();

	return true;
}

bool CMainFrame::LoadObjectNamesToTree()
{
	EverettStructs::EnsureSimObjTypeAmount<5>{};

	using ObjectTypes = EverettEngine::ObjectTypes;

	MFCTreeManager& mfcTree = mainWindow->GetObjectTree();
	std::vector<std::string> objectNames;

	for (size_t i = static_cast<size_t>(ObjectTypes::Solid); i < static_cast<size_t>(ObjectTypes::_SIZE); ++i)
	{
		ObjectTypes currentObjectType = static_cast<ObjectTypes>(i);

		std::string_view subTypeName;
		for (auto objectName : engine.GetNamesByObject(currentObjectType, true))
		{
			if (objectName.find('.') != std::string::npos)
			{
				subTypeName = objectName.substr(0, objectName.find('.'));
				objectName = objectName.substr(objectName.find('.') + 1, std::string::npos);
			}

			switch (currentObjectType)
			{
			case ObjectTypes::Solid:
				mfcTree.AddModelToTree(subTypeName);
				mfcTree.AddSolidToTree(subTypeName, objectName);
				break;
			case ObjectTypes::Light:
				mfcTree.AddLightToTree(subTypeName, objectName);
				break;
			case ObjectTypes::Sound:
				mfcTree.AddSoundToTree(objectName);
				break;
			case ObjectTypes::Collider:
				mfcTree.AddColliderToTree(objectName);
				break;
			}
		}
	}

	return true;
}

void CMainFrame::OnClose()
{
	SwitchScriptIconBlinkTimer(true);

	CWnd::OnClose();
}

void CMainFrame::OnTimer(UINT_PTR idEvent)
{
	if (idEvent == scriptIconBlinkInfo.timerID)
	{
		TickScriptIconBlink();
	}

	CWnd::OnTimer(idEvent);
}

bool CMainFrame::SwitchScriptIconBlinkTimer(bool abort)
{
	bool success = true;
	auto& timerID = scriptIconBlinkInfo.timerID;

	if (!abort && engine.CheckIfScriptsRunning(false))
	{
		if (!timerID)
		{
			success = timerID = SetTimer(ScriptIconBlickTimerID, std::milli::den / 2, nullptr);
		}
	}
	else if (timerID)
	{
		success = KillTimer(timerID);
		timerID = {};

		scriptIconBlinkInfo.active = true; // will flip on tick
		TickScriptIconBlink();
	}

	if (!success)
	{
		Panic("[CRITICAL ERROR] Unable to switch script icon timer", engine);
	}

	return success;
}

void CMainFrame::TickScriptIconBlink()
{
	scriptIconBlinkInfo.tick = true;

	int scriptIconButtonIndex = m_wndToolBar.CommandToIndex(ScriptIconID);
	CRect scriptIconButtonRect;

	m_wndToolBar.GetItemRect(scriptIconButtonIndex, &scriptIconButtonRect);

	m_wndToolBar.InvalidateRect(scriptIconButtonRect);
	m_wndToolBar.UpdateWindow();
}

void CMainFrame::PaintCurrentToolbarButton(LPNMTBCUSTOMDRAW pCustomDraw, CBrush& colorBrush)
{
	CDC dc;
	dc.Attach(pCustomDraw->nmcd.hdc);

	CRect rect = pCustomDraw->nmcd.rc;
	dc.FillRect(rect, &colorBrush);

	dc.Detach();
}

void CMainFrame::OnCustomToolbarDraw(NMHDR* pNMHDR, LRESULT* pResult)
{
	LPNMTBCUSTOMDRAW pCustomDraw = reinterpret_cast<LPNMTBCUSTOMDRAW>(pNMHDR);
	*pResult = CDRF_DODEFAULT;

	switch (pCustomDraw->nmcd.dwDrawStage)
	{
	case CDDS_PREPAINT:
		*pResult = CDRF_NOTIFYITEMDRAW;
		break;
	case CDDS_ITEMPREPAINT:
		if (pCustomDraw->nmcd.dwItemSpec == ScriptIconID && scriptIconBlinkInfo.tick)
		{
			scriptIconBlinkInfo.tick = false;
			scriptIconBlinkInfo.active = !scriptIconBlinkInfo.active;

			if (scriptIconBlinkInfo.active)
			{
				CBrush brush(RGB(255, 255, 0));
				PaintCurrentToolbarButton(pCustomDraw, brush);

				*pResult = TBCDRF_NOBACKGROUND;
			}
		}
		break;
	}
}

void CMainFrame::OnLoadSave(bool load, std::function<bool(const std::string&)> loadSaveFunc)
{
	AdString saveFileType = engine.GetSaveFileType();
	CSaveLoadDlg saveLoadDlg(static_cast<CSaveLoadDlg::Mode>(load), saveFileType);

	if (saveLoadDlg.DoModal() == IDOK)
	{
		CLoadingDialog loadingDlg(
			{
				[this, &saveLoadDlg, &loadSaveFunc]()
				{
					return loadSaveFunc(saveLoadDlg.GetFilePathAndName());
				}
			}
		);

		loadingDlg.DoModal();
	}
}

void CMainFrame::OnLoad()
{
	OnLoadSave(true, [this](const std::string& path){
		try
		{
			return SwitchScriptIconBlinkTimer(true) && engine.LoadWorldFromFile(path, false) && SwitchScriptIconBlinkTimer();
		}
		catch (const EverettException&)
		{
			// Reset the internal state of the engine, do not crash
			engine.ResetEngine();
			return false;
		}
	});
}

void CMainFrame::OnSave()
{
	OnLoadSave(false, [this](const std::string& path) {
		try
		{
			return engine.SaveWorldToFile(path);
		}
		catch (const EverettException&)
		{
			// Can continue execution after failed save
			return false;
		}
	});
}

void CMainFrame::OnLoadModel()
{
	CBrowseAndLoadDialog loadModelDlg(
		"Model",
		[this](std::string& path) { return engine.GetModelInDirList(path); }
	);

	if (loadModelDlg.DoModal() == IDOK)
	{
		CLoadingDialog loadingDlg(
			{
				[this, &loadModelDlg]()
				{
					try
					{
						return engine.CreateModel(loadModelDlg.GetChosenPathAndFilename(), loadModelDlg.GetChosenName());
					}
					catch (const EverettException&)
					{
						engine.DeleteObject(loadModelDlg.GetChosenName());
						return false;
					}
				}
			}
		);

		if (loadingDlg.DoModal() == IDOK && loadingDlg.IsSuccess())
		{
			mainWindow->GetObjectTree().AddModelToTree(loadModelDlg.GetChosenName());
		}

	}
}

void CMainFrame::OnPlaceSolid()
{
	CPlaceObjectDialog placeSolidDlg(
		L"Solid", 
		L"Model", 
		engine.GetCreatedModels()
	);

	if (placeSolidDlg.DoModal() == IDOK)
	{
		engine.CreateSolid(placeSolidDlg.GetChosenObject(), placeSolidDlg.GetNewObjectName());
		mainWindow->GetObjectTree().AddSolidToTree(placeSolidDlg.GetChosenObject(), placeSolidDlg.GetNewObjectName());
	}
}

void CMainFrame::OnPlaceLight()
{
	CPlaceObjectDialog placeLightDlg(
		L"Light", 
		L"Light type",
		engine.GetLightTypeList()
	);

	if (placeLightDlg.DoModal() == IDOK)
	{
		engine.CreateLight(
			placeLightDlg.GetNewObjectName(), 
			static_cast<EverettEngine::LightTypes>(placeLightDlg.GetChosenIndex())
		);
		mainWindow->GetObjectTree().AddLightToTree(placeLightDlg.GetChosenObject(), placeLightDlg.GetNewObjectName());
	}
}

void CMainFrame::OnPlaceSound()
{
	CBrowseAndLoadDialog placeSoundDlg(
		L"Sound", 
		[this](std::string& path) { return engine.GetSoundInDirList(path); }
	);

	if (placeSoundDlg.DoModal() == IDOK)
	{
		engine.CreateSound(placeSoundDlg.GetChosenPathAndFilename(), placeSoundDlg.GetChosenName());
		mainWindow->GetObjectTree().AddSoundToTree(placeSoundDlg.GetChosenName());
	}
}

void CMainFrame::OnPlaceCollider()
{
	CPlaceObjectDialog placeColliderDlg(
		L"Collider",
		L"Collider type",
		[]() -> std::generator<std::string_view> { co_yield { "Box" }; }()
	);

	if (placeColliderDlg.DoModal() == IDOK)
	{
		engine.CreateCollider(placeColliderDlg.GetNewObjectName());
		mainWindow->GetObjectTree().AddColliderToTree(placeColliderDlg.GetNewObjectName());
	}
}

void CMainFrame::OnCameraOptions()
{
	CObjectEditDialog objectEditDlg(engine, EverettEngine::ObjectTypes::Camera, mainWindow->GetSelectedScriptDllInfo());

	objectEditDlg.DoModal();
}

void CMainFrame::OnScriptOptions()
{
	CDLLLoaderDlg dllLoaderDlg(
		mainWindow->GetSelectedScriptDllInfo(), engine, [this]() { SwitchScriptIconBlinkTimer(); }
	);

	dllLoaderDlg.DoModal();
}

void CMainFrame::OnGameProduce()
{
	CGameProducerDlg gameProducerDlg(engine);

	gameProducerDlg.DoModal();
}

LRESULT CMainFrame::ExecuteOnMainThread(WPARAM wParam, LPARAM lParam)
{
	std::function<void()>* funcPtr = reinterpret_cast<std::function<void()>*>(wParam);

	if (funcPtr)
	{
		(*funcPtr)();
	}
		
	return 0;
}

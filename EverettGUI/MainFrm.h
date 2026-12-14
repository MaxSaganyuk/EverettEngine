
// MainFrm.h : interface of the CMainFrame class
//

#pragma once
#include "ChildView.h"

#include "CMainWindow.h"
#include "EverettEngine.h"
#include "NameEditChecker.h"

#include <thread>

class CMainFrame : public CFrameWnd
{
	
public:
	CMainFrame() noexcept;
protected: 
	DECLARE_DYNAMIC(CMainFrame)

// Attributes
public:

// Operations
public:

// Overrides
public:
	virtual BOOL PreCreateWindow(CREATESTRUCT& cs);
	virtual BOOL OnCmdMsg(UINT nID, int nCode, void* pExtra, AFX_CMDHANDLERINFO* pHandlerInfo);

// Implementation
public:
	virtual ~CMainFrame();
#ifdef _DEBUG
	virtual void AssertValid() const;
	virtual void Dump(CDumpContext& dc) const;
#endif

protected:  // control bar embedded members
	CToolBar          m_wndToolBar;
	CStatusBar        m_wndStatusBar;
	CChildView    m_wndView;

// Generated message map functions
protected:
	afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
	afx_msg void OnSetFocus(CWnd *pOldWnd);
	DECLARE_MESSAGE_MAP()

	bool ClearTree();
	bool LoadObjectNamesToTree();

private:
	constexpr static char windowName[] = "EverettGUI";

	constexpr static int ExecuteOnMainThreadID = WM_USER + 6;

	constexpr static int ScriptIconBlickTimerID = 1;

	void OnClose();
	void OnTimer(UINT_PTR idEvent);
	bool SwitchScriptIconBlinkTimer(bool abort = false);
	void TickScriptIconBlink();
	void PaintCurrentToolbarButton(LPNMTBCUSTOMDRAW pCustomDraw, CBrush& colorBrush);
	void OnCustomToolbarDraw(NMHDR* pNMHDR, LRESULT* pResult);

	void OnLoadSave(bool load, std::function<bool(const std::string&)> loadSaveFunc);
	void OnLoad();
	void OnSave();

	void OnLoadModel();
	void OnPlaceSolid();
	void OnPlaceLight();
	void OnPlaceSound();
	void OnPlaceCollider();
	void OnCameraOptions();
	void OnScriptOptions();
	void OnGameProduce();

	afx_msg LRESULT ExecuteOnMainThread(WPARAM wParam, LPARAM lParam);
	EverettEngine engine;
	CMainWindow* mainWindow; // not owner
	std::thread engineRenderThread;

	int windowWidth = GetSystemMetrics(SM_CXSCREEN);
	int windowHeight = GetSystemMetrics(SM_CYSCREEN);

	struct ScriptIconBlinkInfo
	{
		UINT_PTR timerID{};
		bool active{};
		bool tick{};
	};

	ScriptIconBlinkInfo scriptIconBlinkInfo;
};



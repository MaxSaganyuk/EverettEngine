// CObjectMoveDialog.cpp : implementation file
//

#include "pch.h"
#include "EverettGUI.h"
#include "afxdialogex.h"
#include "CObjectMoveDialog.h"

#include <iostream>
#include <gdiplus.h>

// CObjectMoveDialog dialog

IMPLEMENT_DYNAMIC(CObjectMoveDialog, CTrackedDlg)

CObjectMoveDialog::CObjectMoveDialog(
	EverettEngine& engineRef, 
	IObjectSim& object, 
	bool isSolid,
	ObjectTransformType transType, 
	CWnd* pParent
)
	: 
	engineRef(engineRef),
	object(object),
	isSolid(isSolid),
	transType(transType),
	CTrackedDlg(IDD_DIALOG8, pParent)
{

}

CObjectMoveDialog::~CObjectMoveDialog()
{
}

void CObjectMoveDialog::DoDataExchange(CDataExchange* pDX)
{
	CTrackedDlg::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_EDIT1, rateOfChangeEdit);
}

BOOL CObjectMoveDialog::OnInitDialog()
{
	CTrackedDlg::OnInitDialog();

	CString value;
	value.Format(_T("%.4f"), 0.1f);

	rateOfChangeEdit.SetWindowTextW(value);

	return true;
}

void CObjectMoveDialog::OnPaint()
{
	if (!coordBitmap)
	{
		auto coordBitmapRes = MFCUtilities::LoadPNGFromResource(AfxGetResourceHandle(), IDB_PNG1, _T("PNG"));

		if (coordBitmapRes)
		{
			coordBitmap = std::move(*coordBitmapRes);
		}
		else
		{
			std::cerr << coordBitmapRes.error() << '\n';
		}
	}

	CPaintDC dc(this);
	Gdiplus::Graphics graphics(dc.GetSafeHdc());

	if (coordBitmap)
	{
		graphics.DrawImage(coordBitmap.GetBitmapPtr(), 75, 10, 200, 200);
	}
}

BOOL CObjectMoveDialog::OnEraseBkgnd(CDC* pDC)
{
	return true;
}


BEGIN_MESSAGE_MAP(CObjectMoveDialog, CTrackedDlg)
ON_WM_PAINT()
ON_BN_CLICKED(IDC_BUTTON2, &CObjectMoveDialog::OnXPlusButtonClick)
ON_BN_CLICKED(IDC_BUTTON3, &CObjectMoveDialog::OnXMinusButtonClick)
ON_BN_CLICKED(IDC_BUTTON4, &CObjectMoveDialog::OnYPlusButtonClick)
ON_BN_CLICKED(IDC_BUTTON11, &CObjectMoveDialog::OnYMinusButtonClick)
ON_BN_CLICKED(IDC_BUTTON12, &CObjectMoveDialog::OnZPlusButtonClick)
ON_BN_CLICKED(IDC_BUTTON13, &CObjectMoveDialog::OnZMinusButtonClick)
END_MESSAGE_MAP()


// CObjectMoveDialog message handlers

void CObjectMoveDialog::TransformObject(const std::array<DirectionType, 3>& directionValues)
{
	glm::vec3 vector{};

	switch (transType)
	{
	case ObjectTransformType::Position:
		vector = object.GetPositionVectorAddr();
		break;
	case ObjectTransformType::Scale:
		vector = object.GetScaleVectorAddr();
		break;
	case ObjectTransformType::Rotation:
		break;
	default:
		std::unreachable();
	}

	CString value;
	rateOfChangeEdit.GetWindowTextW(value);
	float rateOfChange = static_cast<float>(_tstof(value));

	float x = static_cast<float>(directionValues[0]);
	float y = static_cast<float>(directionValues[1]);
	float z = static_cast<float>(directionValues[2]);
	
	float xChange = x * rateOfChange;
	float yChange = y * rateOfChange;
	float zChange = z * rateOfChange;

	if (rateOfChange != 0.0f)
	{
		vector.x += xChange;
		vector.y += yChange;
		vector.z += zChange;

		switch (transType)
		{
		case ObjectTransformType::Position:
			object.SetPositionVector(vector);
			break;
		case ObjectTransformType::Scale:
			object.SetScaleVector(vector);
			break;
		case ObjectTransformType::Rotation:
			object.SetOrientation(glm::normalize(object.GetOrientationAddr() * CalcOrientationFromRotation(vector)));
			break;
		default:
			std::unreachable();
		}
	}
}

void CObjectMoveDialog::OnXPlusButtonClick()
{
	TransformObject(directions[XPlus]);
}

void CObjectMoveDialog::OnXMinusButtonClick()
{
	TransformObject(directions[XMinus]);
}

void CObjectMoveDialog::OnYPlusButtonClick()
{
	TransformObject(directions[YPlus]);
}

void CObjectMoveDialog::OnYMinusButtonClick()
{
	TransformObject(directions[YMinus]);
}

void CObjectMoveDialog::OnZPlusButtonClick()
{
	TransformObject(directions[ZPlus]);
}

void CObjectMoveDialog::OnZMinusButtonClick()
{
	TransformObject(directions[ZMinus]);
}
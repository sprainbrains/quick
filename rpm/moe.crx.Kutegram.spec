Name:       moe.crx.Kutegram
Summary:    Telegram client for Aurora OS
Version:    1.5.0
Release:    1
Group:      Qt/Qt
License:    GPL-3.0-or-later AND Apache-2.0 AND CC-BY-4.0
URL:        https://github.com/kutegram/quick
Source0:    %{name}-%{version}.tar.bz2

BuildRequires:  pkgconfig(Qt5Core)
BuildRequires:  pkgconfig(Qt5Gui)
BuildRequires:  pkgconfig(Qt5Qml)
BuildRequires:  pkgconfig(Qt5Quick)
BuildRequires:  pkgconfig(Qt5Network)
BuildRequires:  pkgconfig(Qt5Xml)
BuildRequires:  pkgconfig(Qt5Sql)
BuildRequires:  pkgconfig(freetype2)

%description
Kutegram Quick is an unofficial Telegram client written with Qt Quick and C++,
based on the TL schema implementation of the Telegram protocol.

%prep
%autosetup

%build
%qmake5
%make_build

%install
%make_install

%files
%defattr(-,root,root,-)
%{_bindir}/%{name}
%defattr(644,root,root,-)
%{_datadir}/%{name}
%{_datadir}/applications/%{name}.desktop
%{_datadir}/icons/hicolor/*/apps/%{name}.png

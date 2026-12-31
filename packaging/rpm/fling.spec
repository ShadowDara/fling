Name:           fling-lang
Version:        0.2.0
Release:        1%{?dist}
Summary:        Fling scripting language interpreter
License:        Apache-2.0
URL:            https://github.com/shadowdara/fling
Source0:        fling-%{version}.tar.gz

BuildRequires:  gcc-c++ cmake libcurl-devel libffi-devel pkgconf-pkg-config
Requires:       libfling%{?_isa} = %{version}-%{release}

%description
Interpreter for the Fling scripting language.

%package -n libfling
Summary:        Fling shared library
%description -n libfling
Shared library of the Fling interpreter.

%package -n libfling-devel
Summary:        Fling development files
Requires:       libfling%{?_isa} = %{version}-%{release}
Requires:       libcurl-devel
%description -n libfling-devel
Headers and CMake config for linking against libfling.

%prep
%autosetup -n fling-%{version}

%build
%cmake -DCMAKE_BUILD_TYPE=Release -DFLING_PACKAGING=ON
%cmake_build

%check
%ctest

%install
%cmake_install
# Lizenz kommt ueber %%license
rm -rf %{buildroot}%{_datadir}/doc

%files
%license LICENSE
%{_bindir}/fling

%files -n libfling
%license LICENSE
%{_libdir}/libfling.so.0.2*

%files -n libfling-devel
%{_includedir}/fling/
%{_libdir}/libfling.so
%{_libdir}/cmake/fling/

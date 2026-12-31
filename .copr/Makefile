srpm:
	dnf -y install git rpm-build
	git config --global --add safe.directory "*"
	version=$$(tr -cd "0-9." < version); \
	sed "s/^Version:.*/Version:        $$version/" packaging/rpm/fling.spec > $(outdir)/fling.spec && \
	git archive --prefix=fling-$$version/ -o $(outdir)/fling-$$version.tar.gz HEAD && \
	rpmbuild -bs $(outdir)/fling.spec --define "_sourcedir $(outdir)" --define "_srcrpmdir $(outdir)"

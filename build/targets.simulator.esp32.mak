# libepsilon.a : tout Upsilon (apps, escher, kandinsky, poincare, python, ion partagé)
$(BUILD_DIR)/libepsilon.a: $(call flavored_object_for,$(epsilon_src))
	@echo "AR      $@"
	$(Q) rm -f $@
	$(Q) $(AR) rcs $@ $^

HANDY_TARGETS += libepsilon

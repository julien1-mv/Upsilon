#ifndef IA_APP_H
#define IA_APP_H

#include <escher.h>
#include "../shared/expression_field_delegate_app.h"
#include "../shared/poincare_local_pool.h"
#include "family_list_controller.h"

namespace Ia {

class App : public Shared::ExpressionFieldDelegateApp {
public:
  class Descriptor : public ::App::Descriptor {
  public:
    I18n::Message name() override;
    I18n::Message upperName() override;
    const Image * icon() override;
  };
  class Snapshot : public ::App::Snapshot {
  public:
    App * unpack(Container * container) override;
    Descriptor * descriptor() override;
  };
private:
  App(Snapshot * snapshot);
  // Réserve de mémoire des expressions : doit être construite avant les écrans (éditeur d'expressions)
  Shared::PoincareLocalPool m_poincarePool;
  FamilyListController m_familyListController;
  StackViewController m_stackViewController;
};

}

#endif

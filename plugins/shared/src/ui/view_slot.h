#pragma once

// ==============================================================================
// ViewSlot - a pointer to one view that is null from the moment VSTGUI deletes the view
// ==============================================================================
// VSTGUI owns the views of an editor and deletes them at moments a controller does not choose: a template switch, the
// end of a fade, a nested switch, the close of the window. A slot listens to its view and empties itself then.
//
// Assigning another view forgets the one before it. A template switch builds the incoming views first and deletes the
// outgoing ones later; that late deletion leaves the new pointer alone.
//
// The slot does not own the view. It is neither copied nor moved, because the view holds its address. UI thread only.
// ==============================================================================

#include "vstgui/lib/cview.h"
#include "vstgui/lib/iviewlistener.h"

namespace Krate::Plugins {

template <typename T>
class ViewSlot final : private VSTGUI::ViewListenerAdapter {
public:
    ViewSlot() = default;
    ~ViewSlot() override { clear(); }
    ViewSlot(const ViewSlot&) = delete;
    ViewSlot& operator=(const ViewSlot&) = delete;
    ViewSlot(ViewSlot&&) = delete;
    ViewSlot& operator=(ViewSlot&&) = delete;

    /// For a T that derives from CView. Null empties the slot.
    ViewSlot& operator=(T* view) {
        set(view, view);
        return *this;
    }

    /// For an interface: `object` is what the slot hands out, `view` the view that implements it. A null in either
    /// place empties the slot.
    void set(T* object, VSTGUI::CView* view) {
        if (object == nullptr || view == nullptr) {
            clear();
            return;
        }
        if (view != view_) {  // the same view again: it already has this listener
            clear();
            view->registerViewListener(this);
            view_ = view;
        }
        object_ = object;
    }

    /// Empties the slot; the view stays.
    void clear() noexcept {
        if (view_ != nullptr)
            view_->unregisterViewListener(this);
        view_ = nullptr;
        object_ = nullptr;
    }

    [[nodiscard]] T* get() const noexcept { return object_; }
    [[nodiscard]] T* operator->() const noexcept { return object_; }
    operator T*() const noexcept { return object_; }

private:
    // CView::beforeDelete asserts that no listener is left after this call, so clear() unregisters.
    void viewWillDelete(VSTGUI::CView* view) override {
        if (view == view_)
            clear();
    }

    T* object_ = nullptr;
    VSTGUI::CView* view_ = nullptr;
};

} // namespace Krate::Plugins

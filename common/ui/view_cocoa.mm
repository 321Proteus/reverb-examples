/**
 * @file view_cocoa.mm
 * @brief macOS backend: an NSView child created from a runtime-registered
 * subclass with a per-image unique name (rvx_ui is statically linked into
 * several plugin bundles that can share one process, and Objective-C class
 * names are process-global).
 */
#import <Cocoa/Cocoa.h>
#import <objc/runtime.h>

#include "view.h"

#include <cstdio>
#include <memory>

namespace rvx::ui::detail {

namespace {

char g_anchor; ///< address makes the class name unique per loaded image
Class g_class = Nil;
Ivar g_ivar = nullptr;

struct cocoa_view_t;

cocoa_view_t*& slot(id self) {
	return *reinterpret_cast<cocoa_view_t**>(
		reinterpret_cast<char*>(self) + ivar_getOffset(g_ivar));
}

struct cocoa_view_t final : native_view_t {
	NSView* view = nil;
	view_events_t* ev = nullptr;
	std::unique_ptr<canvas_t> cv;
	int w = 0, h = 0;
	int scale = 0;
	bool stale = true;

	~cocoa_view_t() override {
		if (view) {
			slot(view) = nullptr;
			[view removeFromSuperview];
			[view release];
		}
	}

	void invalidate() override {
		stale = true;
		[view setNeedsDisplay:YES];
	}

	void* handle() const override { return view; }

	void draw() {
		NSWindow* win = [view window];
		const int sc = (win && [win backingScaleFactor] >= 1.5) ? 2 : 1;
		if (sc != scale || !cv) {
			scale = sc;
			cv = std::make_unique<canvas_t>(w, h, sc);
			stale = true;
		}
		if (stale) {
			ev->on_render(*cv);
			stale = false;
		}
		const size_t pw = static_cast<size_t>(w * scale);
		const size_t ph = static_cast<size_t>(h * scale);
		CGContextRef ctx = [[NSGraphicsContext currentContext] CGContext];
		CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
		CGDataProviderRef prov = CGDataProviderCreateWithData(
			nullptr, cv->pixels(), pw * ph * 4, nullptr);
		CGImageRef img = CGImageCreate(pw, ph, 8, 32, pw * 4, cs,
			kCGBitmapByteOrder32Little | kCGImageAlphaNoneSkipFirst, prov,
			nullptr, false, kCGRenderingIntentDefault);
		CGContextSaveGState(ctx);
		CGContextTranslateCTM(ctx, 0, h); // the view is flipped
		CGContextScaleCTM(ctx, 1, -1);
		CGContextSetInterpolationQuality(ctx, kCGInterpolationNone);
		CGContextDrawImage(ctx, CGRectMake(0, 0, w, h), img);
		CGContextRestoreGState(ctx);
		CGImageRelease(img);
		CGDataProviderRelease(prov);
		CGColorSpaceRelease(cs);
	}
};

NSPoint local(id self, NSEvent* e) {
	return [(NSView*)self convertPoint:[e locationInWindow] fromView:nil];
}
bool fine_mod(NSEvent* e) {
	return ([e modifierFlags] &
			   (NSEventModifierFlagShift | NSEventModifierFlagControl)) != 0;
}

void imp_draw(id self, SEL, NSRect) {
	if (cocoa_view_t* v = slot(self)) v->draw();
}
BOOL imp_yes(id, SEL) { return YES; }
BOOL imp_yes_ev(id, SEL, NSEvent*) { return YES; }
void imp_down(id self, SEL, NSEvent* e) {
	if (cocoa_view_t* v = slot(self)) {
		const NSPoint p = local(self, e);
		v->ev->on_mouse_down(static_cast<float>(p.x), static_cast<float>(p.y),
			[e clickCount] >= 2, fine_mod(e));
	}
}
void imp_move(id self, SEL, NSEvent* e) {
	if (cocoa_view_t* v = slot(self)) {
		const NSPoint p = local(self, e);
		v->ev->on_mouse_move(
			static_cast<float>(p.x), static_cast<float>(p.y), fine_mod(e));
	}
}
void imp_up(id self, SEL, NSEvent* e) {
	if (cocoa_view_t* v = slot(self)) {
		const NSPoint p = local(self, e);
		v->ev->on_mouse_up(static_cast<float>(p.x), static_cast<float>(p.y));
	}
}
void imp_will_move(id self, SEL, NSWindow*) {
	if (cocoa_view_t* v = slot(self)) v->ev->on_mouse_cancel();
}
void imp_exit(id self, SEL, NSEvent*) {
	if (cocoa_view_t* v = slot(self)) v->ev->on_mouse_leave();
}

bool ensure_class() {
	if (g_class) return true;
	for (int attempt = 0; attempt < 16 && !g_class; ++attempt) {
		char name[64];
		std::snprintf(name, sizeof name, "RvxView_%p_%d",
			static_cast<void*>(&g_anchor), attempt);
		Class c = objc_allocateClassPair([NSView class], name, 0);
		if (!c) continue;
		class_addIvar(
			c, "rvx_view", sizeof(void*), alignof(void*) == 8 ? 3 : 2, "^v");
		class_addMethod(c, @selector(drawRect:),
			reinterpret_cast<IMP>(imp_draw),
			"v@:{CGRect={CGPoint=dd}{CGSize=dd}}");
		class_addMethod(
			c, @selector(isFlipped), reinterpret_cast<IMP>(imp_yes), "c@:");
		class_addMethod(
			c, @selector(isOpaque), reinterpret_cast<IMP>(imp_yes), "c@:");
		class_addMethod(c, @selector(acceptsFirstMouse:),
			reinterpret_cast<IMP>(imp_yes_ev), "c@:@");
		class_addMethod(
			c, @selector(mouseDown:), reinterpret_cast<IMP>(imp_down), "v@:@");
		class_addMethod(c, @selector(mouseDragged:),
			reinterpret_cast<IMP>(imp_move), "v@:@");
		class_addMethod(
			c, @selector(mouseMoved:), reinterpret_cast<IMP>(imp_move), "v@:@");
		class_addMethod(
			c, @selector(mouseUp:), reinterpret_cast<IMP>(imp_up), "v@:@");
		class_addMethod(c, @selector(viewWillMoveToWindow:),
			reinterpret_cast<IMP>(imp_will_move), "v@:@");
		class_addMethod(c, @selector(mouseExited:),
			reinterpret_cast<IMP>(imp_exit), "v@:@");
		objc_registerClassPair(c);
		g_class = c;
	}
	if (!g_class) return false;
	g_ivar = class_getInstanceVariable(g_class, "rvx_view");
	return g_ivar != nullptr;
}

} // namespace

native_view_t* create_view(
	void* parent, view_events_t& events, int width, int height) {
	if (!parent || !ensure_class()) return nullptr;
	NSView* p = (NSView*)parent;
	const CGFloat w = width, h = height;
	const CGFloat y = [p isFlipped] ? 0 : [p bounds].size.height - h;
	NSView* v = [[g_class alloc] initWithFrame:NSMakeRect(0, y, w, h)];
	if (!v) return nullptr;
	auto* cv = new cocoa_view_t;
	cv->view = v;
	cv->ev = &events;
	cv->w = width;
	cv->h = height;
	slot(v) = cv;
	[v setAutoresizingMask:[p isFlipped] ? NSViewMaxXMargin | NSViewMaxYMargin
										 : NSViewMaxXMargin | NSViewMinYMargin];
	NSTrackingArea* ta = [[NSTrackingArea alloc]
		initWithRect:NSZeroRect
			 options:NSTrackingMouseMoved | NSTrackingMouseEnteredAndExited |
					 NSTrackingActiveAlways | NSTrackingInVisibleRect
			   owner:v
			userInfo:nil];
	[v addTrackingArea:ta];
	[ta release];
	[p addSubview:v];
	return cv;
}

} // namespace rvx::ui::detail

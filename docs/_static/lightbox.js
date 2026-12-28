(function () {
  "use strict";

  var REDUCED_MOTION_QUERY = "(prefers-reduced-motion: reduce)";
  var MIN_NATURAL_EDGE = 120;
  var MIN_RENDERED_EDGE = 72;

  function prefersReducedMotion() {
    return (
      typeof window.matchMedia === "function" &&
      window.matchMedia(REDUCED_MOTION_QUERY).matches
    );
  }

  function cleanText(node) {
    if (!node) return "";
    var clone = node.cloneNode(true);
    var links = clone.querySelectorAll(".headerlink");
    for (var i = 0; i < links.length; i++) {
      links[i].remove();
    }
    return (clone.textContent || "").replace(/\s+/g, " ").trim();
  }

  function extractCardTitle(img) {
    var card = img.closest(".sd-card");
    if (!card) return "";
    var header = card.querySelector(".sd-card-header, .sd-card-title");
    return cleanText(header);
  }

  function extractCaption(img) {
    var figure = img.closest("figure");
    if (figure) {
      var cap = figure.querySelector("figcaption");
      var capText = cleanText(cap);
      if (capText) return capText;
    }
    return (img.getAttribute("alt") || "").trim();
  }

  function isExpandableImage(img) {
    if (!img) return false;
    if (img.closest(".mermaid, .be-no-lightbox, .headerlink, header, nav, aside")) {
      return false;
    }
    if (!img.closest("figure, a.image-reference, .sd-card-body")) {
      return false;
    }
    var src = img.getAttribute("src") || "";
    if (!src) return false;
    if (img.complete && img.naturalWidth > 0 && img.naturalHeight > 0) {
      if (img.naturalWidth < MIN_NATURAL_EDGE && img.naturalHeight < MIN_NATURAL_EDGE) {
        return false;
      }
    }
    var rect = img.getBoundingClientRect();
    if (rect.width > 0 && rect.height > 0 && rect.width < MIN_RENDERED_EDGE) {
      return false;
    }
    return true;
  }

  function createSvgIcon(paths, viewBox) {
    var svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
    svg.setAttribute("viewBox", viewBox || "0 0 24 24");
    svg.setAttribute("width", "16");
    svg.setAttribute("height", "16");
    svg.setAttribute("fill", "none");
    svg.setAttribute("stroke", "currentColor");
    svg.setAttribute("stroke-width", "2");
    svg.setAttribute("stroke-linecap", "round");
    svg.setAttribute("stroke-linejoin", "round");
    svg.setAttribute("aria-hidden", "true");
    svg.innerHTML = paths;
    return svg;
  }

  function buildMediaWrapper(img) {
    var figure = img.closest("figure");
    var anchor = img.closest("a.image-reference");
    var targetNode = anchor && (!figure || figure.contains(anchor)) ? anchor : img;
    var parent = targetNode.parentNode;
    if (!parent) return null;

    var media = parent.closest(".be-figure-media");
    if (!media) {
      media = document.createElement("div");
      media.className = "be-figure-media";
      parent.insertBefore(media, targetNode);
      media.appendChild(targetNode);
    }

    if (figure) {
      figure.classList.add("be-figure-zoomable");
    }

    var zoomBtn = document.createElement("button");
    zoomBtn.type = "button";
    zoomBtn.className = "be-zoom-btn";
    zoomBtn.setAttribute("aria-label", "Ampliar captura");
    zoomBtn.title = "Ampliar captura";
    zoomBtn.appendChild(
      createSvgIcon(
        '<polyline points="15 3 21 3 21 9"></polyline>' +
          '<polyline points="9 21 3 21 3 15"></polyline>' +
          '<line x1="21" y1="3" x2="14" y2="10"></line>' +
          '<line x1="3" y1="21" x2="10" y2="14"></line>'
      )
    );
    var label = document.createElement("span");
    label.textContent = "Ampliar";
    zoomBtn.appendChild(label);
    media.appendChild(zoomBtn);

    if (anchor) {
      anchor.setAttribute("aria-label", "Ampliar captura");
    }

    return { media: media, zoomBtn: zoomBtn, anchor: anchor };
  }

  function buildLightboxDom() {
    var root = document.createElement("div");
    root.className = "be-lightbox";
    root.setAttribute("role", "dialog");
    root.setAttribute("aria-modal", "true");
    root.setAttribute("aria-hidden", "true");
    root.setAttribute("aria-labelledby", "be-lightbox-title");

    var backdrop = document.createElement("div");
    backdrop.className = "be-lightbox-backdrop";

    var shell = document.createElement("div");
    shell.className = "be-lightbox-shell";

    var topbar = document.createElement("div");
    topbar.className = "be-lightbox-topbar";

    var meta = document.createElement("div");
    meta.className = "be-lightbox-meta";

    var counter = document.createElement("span");
    counter.className = "be-lightbox-counter";

    var title = document.createElement("span");
    title.id = "be-lightbox-title";
    title.className = "be-lightbox-title";

    meta.appendChild(counter);
    meta.appendChild(title);

    var closeBtn = document.createElement("button");
    closeBtn.type = "button";
    closeBtn.className = "be-lightbox-close";
    closeBtn.setAttribute("aria-label", "Cerrar vista ampliada (Esc)");
    closeBtn.title = "Cerrar (Esc)";
    closeBtn.appendChild(
      createSvgIcon(
        '<line x1="18" y1="6" x2="6" y2="18"></line>' +
          '<line x1="6" y1="6" x2="18" y2="18"></line>'
      )
    );

    topbar.appendChild(meta);
    topbar.appendChild(closeBtn);

    var stage = document.createElement("div");
    stage.className = "be-lightbox-stage";

    var prevBtn = document.createElement("button");
    prevBtn.type = "button";
    prevBtn.className = "be-lightbox-nav be-lightbox-prev";
    prevBtn.setAttribute("aria-label", "Captura anterior");
    prevBtn.title = "Anterior (Flecha izquierda)";
    prevBtn.appendChild(createSvgIcon('<polyline points="15 18 9 12 15 6"></polyline>'));

    var nextBtn = document.createElement("button");
    nextBtn.type = "button";
    nextBtn.className = "be-lightbox-nav be-lightbox-next";
    nextBtn.setAttribute("aria-label", "Captura siguiente");
    nextBtn.title = "Siguiente (Flecha derecha)";
    nextBtn.appendChild(createSvgIcon('<polyline points="9 18 15 12 9 6"></polyline>'));

    var stageInner = document.createElement("div");
    stageInner.className = "be-lightbox-stage-inner";

    var frame = document.createElement("div");
    frame.className = "be-lightbox-frame";

    var fullImg = document.createElement("img");
    fullImg.className = "be-lightbox-img";
    fullImg.alt = "";
    fullImg.draggable = false;

    frame.appendChild(fullImg);
    stageInner.appendChild(frame);

    stage.appendChild(prevBtn);
    stage.appendChild(stageInner);
    stage.appendChild(nextBtn);

    var caption = document.createElement("p");
    caption.className = "be-lightbox-caption";

    shell.appendChild(topbar);
    shell.appendChild(stage);
    shell.appendChild(caption);

    root.appendChild(backdrop);
    root.appendChild(shell);
    document.body.appendChild(root);

    return {
      root: root,
      backdrop: backdrop,
      shell: shell,
      counter: counter,
      title: title,
      closeBtn: closeBtn,
      stage: stage,
      stageInner: stageInner,
      frame: frame,
      fullImg: fullImg,
      prevBtn: prevBtn,
      nextBtn: nextBtn,
      caption: caption,
    };
  }

  function initLightbox() {
    var main = document.querySelector('article[role="main"]');
    if (!main) return;

    var candidates = Array.prototype.slice.call(main.querySelectorAll("img"));
    var items = [];

    candidates.forEach(function (img) {
      if (!isExpandableImage(img)) return;
      var wrapped = buildMediaWrapper(img);
      if (!wrapped) return;

      var index = items.length;
      items.push({
        img: img,
        media: wrapped.media,
        zoomBtn: wrapped.zoomBtn,
        anchor: wrapped.anchor,
        title: extractCardTitle(img),
        caption: extractCaption(img),
        alt: (img.getAttribute("alt") || "").trim(),
      });

      var onTrigger = function (event) {
        if (event.metaKey || event.ctrlKey || event.shiftKey || event.altKey) {
          return;
        }
        event.preventDefault();
        event.stopPropagation();
        openAt(index);
      };

      wrapped.media.addEventListener("click", onTrigger);
      wrapped.zoomBtn.addEventListener("click", onTrigger);
    });

    if (!items.length) return;

    var ui = buildLightboxDom();
    var activeIndex = -1;
    var isOpen = false;
    var isClosing = false;
    var lastFocused = null;
    var closeTimer = null;
    var slideTimer = null;
    var touchStartX = null;
    var touchStartY = null;

    function lockScroll() {
      var scrollbarW = window.innerWidth - document.documentElement.clientWidth;
      if (scrollbarW > 0) {
        document.documentElement.style.setProperty(
          "--be-scrollbar-comp",
          scrollbarW + "px"
        );
      }
      document.documentElement.classList.add("be-lightbox-scroll-lock");
    }

    function unlockScroll() {
      document.documentElement.classList.remove("be-lightbox-scroll-lock");
      document.documentElement.style.removeProperty("--be-scrollbar-comp");
    }

    function renderItem(index) {
      var item = items[index];
      var src = item.img.currentSrc || item.img.getAttribute("src") || "";
      ui.fullImg.src = src;
      ui.fullImg.alt = item.alt || item.title || "Captura de BlueEmulator";

      var displayTitle = item.title || item.alt || "Captura de BlueEmulator";
      ui.title.textContent = displayTitle;
      ui.counter.textContent = index + 1 + " / " + items.length;
      ui.counter.hidden = items.length <= 1;

      if (item.caption && item.caption !== displayTitle) {
        ui.caption.textContent = item.caption;
        ui.caption.hidden = false;
      } else if (item.caption && !item.title) {
        ui.caption.textContent = item.caption;
        ui.caption.hidden = false;
      } else {
        ui.caption.textContent = "";
        ui.caption.hidden = true;
      }

      var showNav = items.length > 1;
      ui.prevBtn.hidden = !showNav;
      ui.nextBtn.hidden = !showNav;
    }

    function computeThumbTransform(index) {
      var rect = items[index].img.getBoundingClientRect();
      var vw = window.innerWidth || document.documentElement.clientWidth;
      var vh = window.innerHeight || document.documentElement.clientHeight;
      if (
        rect.width < 20 ||
        rect.height < 20 ||
        rect.bottom < -40 ||
        rect.top > vh + 40
      ) {
        return null;
      }
      var ratio = rect.width / Math.max(rect.height, 1);
      var maxW = Math.min(vw * 0.88, 1280);
      var maxH = Math.min(vh * 0.74, 820);
      var destW = maxW;
      var destH = destW / ratio;
      if (destH > maxH) {
        destH = maxH;
        destW = destH * ratio;
      }
      var dx = rect.left + rect.width / 2 - vw / 2;
      var dy = rect.top + rect.height / 2 - vh / 2;
      var scale = Math.max(0.22, Math.min(0.9, rect.width / Math.max(destW, 1)));
      return "translate3d(" + dx.toFixed(1) + "px, " + dy.toFixed(1) + "px, 0) scale(" + scale.toFixed(3) + ")";
    }

    function openAt(index) {
      if (closeTimer) {
        clearTimeout(closeTimer);
        closeTimer = null;
      }
      isClosing = false;
      activeIndex = index;
      lastFocused = document.activeElement;

      renderItem(index);
      lockScroll();

      ui.root.classList.remove("is-open", "is-closing");
      ui.root.classList.add("is-mounted");
      ui.root.setAttribute("aria-hidden", "false");

      if (prefersReducedMotion()) {
        ui.stageInner.style.transition = "";
        ui.stageInner.style.transform = "";
        ui.stageInner.style.opacity = "";
        ui.root.classList.add("is-open");
      } else {
        var fromTransform = computeThumbTransform(index);
        ui.stageInner.style.transition = "none";
        ui.stageInner.style.opacity = "0";
        ui.stageInner.style.transform =
          fromTransform || "translate3d(0, 18px, 0) scale(0.93)";
        void ui.stageInner.offsetWidth;

        window.requestAnimationFrame(function () {
          ui.stageInner.style.transition = "";
          ui.stageInner.style.transform = "";
          ui.stageInner.style.opacity = "";
          ui.root.classList.add("is-open");
        });
      }

      isOpen = true;
      window.setTimeout(function () {
        if (isOpen && !isClosing) {
          ui.closeBtn.focus({ preventScroll: true });
        }
      }, 20);
    }

    function finishClose() {
      isOpen = false;
      isClosing = false;
      ui.root.classList.remove("is-mounted", "is-open", "is-closing");
      ui.root.setAttribute("aria-hidden", "true");
      ui.stageInner.style.transition = "";
      ui.stageInner.style.transform = "";
      ui.stageInner.style.opacity = "";
      ui.frame.classList.remove("is-switching-next", "is-switching-prev");
      unlockScroll();

      if (lastFocused && typeof lastFocused.focus === "function") {
        lastFocused.focus({ preventScroll: true });
      }
      lastFocused = null;
    }

    function close() {
      if (!isOpen || isClosing) return;
      isClosing = true;

      if (prefersReducedMotion()) {
        finishClose();
        return;
      }

      var toTransform = computeThumbTransform(activeIndex);
      ui.root.classList.remove("is-open");
      ui.root.classList.add("is-closing");
      ui.stageInner.style.transform =
        toTransform || "translate3d(0, 14px, 0) scale(0.94)";
      ui.stageInner.style.opacity = "0";

      closeTimer = window.setTimeout(finishClose, 260);
    }

    function step(delta) {
      if (!isOpen || isClosing || items.length <= 1) return;
      var nextIndex = (activeIndex + delta + items.length) % items.length;
      activeIndex = nextIndex;

      if (slideTimer) {
        clearTimeout(slideTimer);
        slideTimer = null;
      }

      if (prefersReducedMotion()) {
        renderItem(nextIndex);
        return;
      }

      var enterClass = delta >= 0 ? "is-switching-next" : "is-switching-prev";
      ui.frame.classList.remove("is-switching-next", "is-switching-prev");
      renderItem(nextIndex);
      void ui.frame.offsetWidth;
      ui.frame.classList.add(enterClass);
      slideTimer = window.setTimeout(function () {
        ui.frame.classList.remove("is-switching-next", "is-switching-prev");
      }, 260);
    }

    ui.closeBtn.addEventListener("click", close);
    ui.prevBtn.addEventListener("click", function (e) {
      e.stopPropagation();
      step(-1);
    });
    ui.nextBtn.addEventListener("click", function (e) {
      e.stopPropagation();
      step(1);
    });

    ui.root.addEventListener("click", function (event) {
      if (!isOpen) return;
      var clickedInteractive = event.target.closest(
        ".be-lightbox-frame, .be-lightbox-topbar, .be-lightbox-nav, .be-lightbox-caption"
      );
      if (!clickedInteractive) {
        close();
      }
    });

    document.addEventListener("keydown", function (event) {
      if (!isOpen) return;
      if (event.key === "Escape") {
        event.preventDefault();
        close();
      } else if (event.key === "ArrowRight") {
        event.preventDefault();
        step(1);
      } else if (event.key === "ArrowLeft") {
        event.preventDefault();
        step(-1);
      } else if (event.key === "Tab") {
        var focusables = [ui.closeBtn, ui.prevBtn, ui.nextBtn].filter(function (el) {
          return !el.hidden;
        });
        if (!focusables.length) return;
        var currentIdx = focusables.indexOf(document.activeElement);
        if (event.shiftKey) {
          if (currentIdx <= 0) {
            event.preventDefault();
            focusables[focusables.length - 1].focus();
          }
        } else if (currentIdx === focusables.length - 1 || currentIdx === -1) {
          event.preventDefault();
          focusables[0].focus();
        }
      }
    });

    ui.stage.addEventListener(
      "touchstart",
      function (event) {
        if (!event.touches || event.touches.length !== 1) return;
        touchStartX = event.touches[0].clientX;
        touchStartY = event.touches[0].clientY;
      },
      { passive: true }
    );

    ui.stage.addEventListener(
      "touchend",
      function (event) {
        if (touchStartX === null || !event.changedTouches || !event.changedTouches.length) {
          return;
        }
        var dx = event.changedTouches[0].clientX - touchStartX;
        var dy = event.changedTouches[0].clientY - touchStartY;
        touchStartX = null;
        touchStartY = null;
        if (Math.abs(dx) > 42 && Math.abs(dx) > Math.abs(dy) * 1.4) {
          step(dx < 0 ? 1 : -1);
        }
      },
      { passive: true }
    );
  }

  if (document.readyState === "loading") {
    document.addEventListener("DOMContentLoaded", initLightbox);
  } else {
    initLightbox();
  }
})();

// get language from html element's lang attribute to lower case
var lang = $("html").attr("lang").split("-")[0].toLowerCase();

var content;
// get editPage element's parent element's href
var sourceUrl = $("#editPage").parent().attr("href");
if (lang == "zh") {
    content = "<div>查看<a href='" + sourceUrl + "' target='_blank'>源文档</a></div><div>修改文档请参考<a href='/share_docs/zh/' target='_blank'>贡献编辑文档指南</a></div>";
} else {
    content = "<div>View <a href='" + sourceUrl + "' target='_blank'>source doc</a></div><div>For editing, please refer to <a href='/share_docs/en/' target='_blank'>contribution guide</a></div>";
}
// add editPageHelp after editPage's parent element
$("#editPage").parent().after("<div id='editPageHelp' style='display:none;'>" + content + "</div>");
// remove editPage element's href and add click event
$("#editPage").parent().removeAttr("href").click(function() {
    // show editPageHelp if editPageHelp is hidden
    if ($("#editPageHelp").is(":hidden")) {
        $("#editPageHelp").show();
    }
    // hide editPageHelp if editPageHelp is shown
    else {
        $("#editPageHelp").hide();
    }
});

document.addEventListener('DOMContentLoaded', () => {
    // 可能的搜索容器选择器（尽量覆盖常见版本）
    const candidates = [
      '#search', '#search-box', '#search_panel',
      '.search-panel', '.doc-search', '.search'
    ];
    const slot = document.querySelector('#navbar-search-slot');
    if (!slot) return;
  
    // —— 禁用外层 <a>，避免点击占位项跳转 404 —— //
    const anchor = slot.closest('a, [role="link"]');
    if (anchor) {
      anchor.setAttribute('aria-disabled', 'true');
      anchor.setAttribute('tabindex', '-1');
      if (anchor.hasAttribute('href')) anchor.setAttribute('href', '#');
      anchor.addEventListener('click', e => e.preventDefault());
      // 父 a 不吃事件，但 slot 内部可交互
      const style = document.createElement('style');
      style.textContent = `
        a[aria-disabled="true"] { pointer-events: none; }
        #navbar-search-slot, #navbar-search-slot * { pointer-events: auto; }
      `;
      document.head.appendChild(style);
    }
  
    function findSearchEl() {
      // 1) 直接命中已知容器
      for (const sel of candidates) {
        const el = document.querySelector(sel);
        if (el && el.nodeType === 1) return el;
      }
      // 2) 兜底：通过 input 回溯父容器
      const input = document.querySelector('input[type="search"], input.search-input');
      if (input) return input.closest('.search, .search-panel, .search-box, form, div') || input.parentElement;
      return null;
    }
  
    function moveOnce() {
      let searchEl = findSearchEl();
      if (!searchEl) return false;
  
      // 挪动到占位槽
      slot.innerHTML = ''; // 清占位
      slot.appendChild(searchEl);
  
      // 可选：给输入框加个最小宽度
      const input = slot.querySelector('input[type="search"], input.search-input, input');
      if (input) input.style.minWidth = '220px';
      return true;
    }
  
    // 先尝试一次；若失败则重试（插件晚加载）
    if (!moveOnce()) {
      const start = Date.now();
      const timer = setInterval(() => {
        if (moveOnce() || Date.now() - start > 5000) clearInterval(timer);
      }, 150);
    }
  });
  
  


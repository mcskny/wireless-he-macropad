const tabs = document.querySelectorAll('[data-panel]');
for (const tab of tabs) {
    tab.addEventListener('click', () => {
        for (const other of tabs) {
            const active = other === tab;
            other.setAttribute('aria-pressed', String(active));
            document.getElementById(other.getAttribute('aria-controls')).hidden = !active;
        }
    });
}

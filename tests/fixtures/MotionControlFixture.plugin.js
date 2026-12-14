/**
 * @name MotionControlFixture
 * @version 1.0.0
 * @description A disposable button for the Windows input-window test.
 * @author BetterPhoenix
 */
// SPDX-License-Identifier: Apache-2.0
module.exports = class {
    start() {
        const button = this.button = document.createElement('button');
        button.textContent = 'Move';
        Object.assign(button.style, {
            position: 'fixed', left: '46px', top: '38px', width: '104px',
            height: '34px', color: '#ffffff', backgroundColor: '#355fb7'
        });
        button.addEventListener('click', () => {
            button.style.left = button.style.left === '46px' ? '174px' : '46px';
            button.textContent = button.style.left === '46px' ? 'Move' : 'Return';
        });
        document.body.appendChild(button);
    }
    stop() { this.button.remove(); }
};
